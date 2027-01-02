#pragma once
// The ELF writer.
#include "interop/shared/lower.cpp"

namespace Ftl::Backend {
using IR::ext;
using DynamicImage = Plugin::Image;
// FTLC's writer makes the image; this appends one writable segment with everything about dynamic linking, and
// section headers (GNU ld wants them to link against the library).

constexpr u16 header_count = 5;

static bool from_outside(const Global::Reloc& r) { return r.global_index < 0 && r.string_index < 0 && r.addend < 0; }

static void mark_kept(const IR::Module& m, Vec<u8>& live, Vec<i32>& work) {
    auto mark = [&](i32 g) {
        if (!live[g]) live[g] = 1, work.push_back(g);
    };
    if (ext(m).keep >= 0) mark(ext(m).keep);
    for (i32 g : ext(m).foreign.keep) mark(g);
    for (const auto& v : ext(m).foreign.vars) mark(v.global);
    for (i32 g : ext(m).frames) mark(g);
    for (const auto& [name, g] : ext(m).var_exports) {
        mark(g);
        if (auto d = ext(m).descriptors.find(g); d != ext(m).descriptors.end()) mark(d->second);
    }
    // A library's own thread-local is named by its slot only.
    for (const Ftlx::Slot& s : ext(m).slots)
        if (s.own >= 0) mark(s.own);
}



// Fills in one of ARM64's instructions, w at 'at', that names the address s, or a thread-local 'from_tp' from the
// thread's pointer. Returns what is wrong, or null.
static const char* arm64_fix(u32& w, Ftlx::ForeignFix::Kind kind, u64 at, u64 s, u64 from_tp, const Vec<u64>& global_at,
    const Ftlx::ForeignTarget& to) {
    using Fix = Ftlx::ForeignFix;
    static constexpr const char* far = "an address too far away for the code";
    auto put = [&](u64 v, u32 from, u32 bits) {
        const u32 mask = (1u << bits) - 1;
        w = (w & ~(mask << from)) | (u32(v) & mask) << from;
    };
    auto distance = [&](u32 from, u32 bits) -> const char* {  // in instructions
        const i64 v = i64(s - at);
        if (v & 3 || v >= i64{2} << bits || v < -(i64{2} << bits)) return far;
        put(u64(v >> 2), from, bits);
        return nullptr;
    };
    auto split = [&](i64 v) -> const char* {  // adr and adrp
        if (v >= i64{1} << 20 || v < -(i64{1} << 20)) return far;
        put(u64(v), 29, 2), put(u64(v >> 2), 5, 19);
        return nullptr;
    };
    auto low = [&](u64 v, u32 bits) -> const char* {
        const u32 scale = a64_lo12_scale(w);
        if (v & ((1u << scale) - 1)) return "an address that isn't aligned as the code needs it";
        put((v & ((1u << bits) - 1)) >> scale, 10, 12);
        return nullptr;
    };
    const bool none = to.kind == Ftlx::ForeignTarget::Null;  // (a weak name that nobody defines)
    const i64 tp = i64(from_tp);
    switch (kind) {
        case Fix::Call26:
            if (none) return w = 0xD503201F, nullptr;  // (never made: nop)
            return distance(0, 26);
        case Fix::Imm19: return distance(5, 19);
        case Fix::Imm14: return distance(5, 14);
        case Fix::Adr21: return none ? (w = 0xD2800000 | (w & 31), nullptr) : split(i64(s - at));
        case Fix::Page21: return none ? (w = 0xD2800000 | (w & 31), nullptr) : split(i64(s >> 12) - i64(at >> 12));
        case Fix::Low12: return low(s, 12);
        case Fix::Low15: return low(s - (global_at[usize(to.index)] & ~u64{4095}), 15);
        // (with FTLC's own C library thread-locals stand before the thread's pointer: sub in place of add)
        case Fix::TpHigh12: case Fix::TpLow12: {
            const u64 v = u64(tp < 0 ? -tp : tp);
            if (v >> 24) return "too many thread-local variables for the code";
            if (tp < 0) {
                if ((w & 0x7F800000) != 0x11000000)
                    return "a thread-local variable: link it with --libc=system, or compile it with -fPIC";
                w |= 1u << 30;
            }
            if (kind == Fix::TpLow12) return low(v, 12);
            put(v >> 12, 10, 12);
            return nullptr;
        }
        case Fix::TpHigh16:
            if (tp != i32(tp)) return "too many thread-local variables for the code";
            if (tp < 0) w &= ~(1u << 30);  // movn: the other bits are ones
            put(u64(tp < 0 ? ~tp : tp) >> 16, 5, 16);
            return nullptr;
        case Fix::TpLow16: put(from_tp, 5, 16); return nullptr;
        default: return "internal: an unknown kind of relocation";
    }
}

// Fills in what is not a word with an address: the code and tables of other compilers' object files.
struct FixPlaces {
    u64 image_base, text, thread_pointer, tls_start, frames;
    const Vec<u64>& at;
    u8* code;  // null: 'image_at' has it too
};
static void foreign_fixes(const IR::Module& m, const FixPlaces& x, auto image_at) {
    using Fix = Ftlx::ForeignFix;
    using Target = Ftlx::ForeignTarget;
    const u64 text = x.text, tcb = x.thread_pointer;
    auto address = [&](const Target& t) -> u64 {
        switch (t.kind) {
            case Target::Text: return text + ext(m).foreign.text + t.at;
            case Target::Data: return x.at[t.index] + t.at;
            case Target::Fn: {
                const IR::Function* f = ext(m).fns[usize(t.index)];
                if (!f || f->text_pos < 0) fatal("internal: a function that object files use was not written");
                return text + u64(f->text_pos) + t.at;
            }
            case Target::Absolute: return t.at;
            case Target::Frames: return x.frames + t.at;
            default: return 0;
        }
    };
    for (const Fix& f : ext(m).foreign.fixes) {
        if (f.at.kind == Target::Data && !x.at[f.at.index]) continue;  // (a word nothing uses: it is not in the image)
        const u64 at = address(f.at), s = address(f.to) + u64(f.addend);
        u8* to =
            f.at.kind == Target::Text && x.code ? x.code + ext(m).foreign.text + f.at.at : reinterpret_cast<u8*>(image_at(at));
        auto bad = [&](const char* why) { fatal("'%s': %s", f.from ? f.from->c_str() : "object files", why); };
        auto put32 = [&](u64 v, bool sign = true) {
            if (sign ? i64(v) != i32(v) : v != u32(v)) bad("an address too far away for the code");
            const u32 w = u32(v);
            std::memcpy(to, &w, 4);
        };
        auto put64 = [&](u64 v) { std::memcpy(to, &v, 8); };
        const bool absolute = f.kind == Fix::Abs32 || f.kind == Fix::Abs32S || f.kind == Fix::Abs64;
        if (absolute && x.image_base == 0 && f.to.kind != Target::Absolute && f.to.kind != Target::Null)
            bad("its code has absolute addresses: compile it with -fPIC, or link without -pie and -shared");
        switch (f.kind) {
            // (a call of a weak function nobody defines: never made)
            case Fix::Pc32: f.to.kind == Target::Null ? put32(0) : put32(s - at); break;
            case Fix::Pc64: put64(f.to.kind == Target::Null ? 0 : s - at); break;
            case Fix::Abs32: put32(s, false); break;
            case Fix::Abs32S: put32(s); break;
            case Fix::Abs64: put64(s); break;
            case Fix::TpOff32: put32(s - tcb); break;
            case Fix::TpOff64: put64(s - tcb); break;
            case Fix::DtpOff32: put32(s - x.tls_start); break;
            case Fix::DtpOff64: put64(s - x.tls_start); break;
            default: {
                u32 w;
                std::memcpy(&w, to, 4);
                if (const char* why = arm64_fix(w, f.kind, at, s, s - tcb, x.at, f.to)) bad(why);
                std::memcpy(to, &w, 4);
            }
        }
    }
}

// What the unwinder looks functions up in (.eh_frame_hdr): for each table's entries where the function starts and where
// the entry is, sorted. Returns its address, 0 if there is none.
static u64 frame_header(const IR::Module& m, const DynamicImage& x, auto image_at, Vec<u8>& seg, u64 addr) {
    struct Entry { u64 pc, at; };
    Vec<Entry> all;
    auto read = [&](u64 at, auto v) { return std::memcpy(&v, image_at(at), sizeof v), v; };
    auto skip = [&](u64& at) { while (read(at++, u8{}) & 0x80) {} };
    auto encoding = [&](u64 cie) -> u8 {  // how its functions' addresses are written
        u64 at = cie + 9;
        String how;
        while (const char c = read(at++, char{})) how += c;
        if (!how.starts_with('z')) return 0;
        skip(at), skip(at), skip(at), skip(at);  // (two factors, the return address, the length)
        for (char c : how.substr(1)) {
            if (c == 'R') return read(at, u8{});
            if (c == 'L') ++at;
            if (c == 'P') at += (read(at, u8{}) & 7) == 3 ? 5 : 9;
        }
        return 0;
    };
    for (i32 g : ext(m).frames) {
        if (!x.live[g]) continue;
        for (u64 at = x.at[g], end = at + m.globals[g].size; at + 8 <= end;) {
            const u32 size = read(at, u32{});
            if (size >= end - at - 3) fatal("damaged .eh_frame");
            if (const u32 back = size ? read(at + 4, u32{}) : 0) {
                u64 pc = 0;
                switch (const u8 how = encoding(at + 4 - back)) {
                    case 0: pc = read(at + 8, u64{}); break;
                    case 0x03: pc = read(at + 8, u32{}); break;
                    case 0x1b: pc = u64(i64(read(at + 8, i32{}))); if (pc) pc += at + 8; break;
                    case 0x1c: pc = read(at + 8, u64{}); if (pc) pc += at + 8; break;
                    default: fatal("a .eh_frame with addresses of kind %d: not supported", int(how));
                }
                if (pc) all.push_back({pc, at});  // (0: a function that another file has too)
            }
            at += 4 + size;
        }
    }
    if (all.empty()) return 0;
    std::ranges::stable_sort(all, {}, &Entry::pc);
    while (seg.size() % 8) seg.push_back(0);
    const u64 here = addr + seg.size();
    auto put = [&](auto v) {
        seg.insert(seg.end(), reinterpret_cast<const u8*>(&v), reinterpret_cast<const u8*>(&v) + sizeof v);
    };
    put(u32{
        0x3b'03'1b'01});  // version 1; the table: a distance from itself; the number of entries; distances from here
    put(i32(x.at[ext(m).frames[0]] - here - 4)), put(u32(all.size()));
    for (const Entry& e : all) put(i32(e.pc - here)), put(i32(e.at - here));
    return here;
}

// What is written for the loader, in the order of write(): symbols, relocations, the libraries, the dynamic section,
// headers.
template <class ImageAt> struct DynamicSegment {
    using Slot = Ftlx::Slot;
#if defined(FTL_ARCH_A64)
    enum : u32 {
        RelNone,
        Rel64 = 257,
        RelCopy = 1024,
        RelJump = 1026,
        RelRelative,
        RelDtpMod,
        RelDtpOff,
        RelTlsDesc = 1031
    };
#else
    enum : u32 {
        RelNone,
        Rel64 = 1,
        RelCopy = 5,
        RelJump = 7,
        RelRelative = 8,
        RelDtpMod = 16,
        RelDtpOff = 17,
        RelTlsDesc = 36
    };
#endif
    struct Sym {
        String name;
        u8 info;
        u16 section;
        u64 value;
        u16 version = 1;
        u64 size = 0;
    };
    struct Rela {
        u64 at, info;
        i64 add;
    };
    struct Need {
        String version;
        u16 number;
    };
    static constexpr StringView interp = Ftlx::loader_path;

    const LinkImage& img;
    const IR::Module& m;
    const DynamicImage& x;
    ImageAt image_at;
    // The system's loader relocates what it loads; ftlc's own programs do that themselves.
    const bool loaded = Ftlx::dyn.shared || (Ftlx::dyn.system && img.pie),
               program = Ftlx::dyn.system && !Ftlx::dyn.shared;
    Vec<Sym> syms{{"", 0, 0, 0, 0}};
    Vec<Rela> relas;
    Vec<Vec<Need>> needs{Ftlx::dyn.libs.size()};  // of each library: versions of its symbols
    Vec<u8> used = Vec<u8>(Ftlx::dyn.libs.size(), 0);
    u16 last_version = 1;
    UnorderedMap<String, u32> outside;  // a name's number in syms
    UnorderedSet<StringView> required;
    Vec<u8> seg;  // the segment's bytes, at addr, in the file at off
    u64 off = 0, addr = 0;
    String strs = String(1, '\0');
    Vec<Pair<u64, u64>> dyn;  // the dynamic section: tag, value
    u64 sym_addr = 0, hash_addr = 0, rela_addr = 0, init_addr = 0, frames_addr = 0, frames_end = 0, interp_addr = 0,
        str_addr = 0, dyn_addr = 0;

    static u8 global(u8 type) { return u8(1 << 4 | type); }
    static u32 hash_of(StringView name) {
        u32 h = 0;
        for (char c : name) {
            h = (h << 4) + u8(c);
            u32 g = h & 0xf0000000u;
            h = (h ^ g >> 24) & ~g;
        }
        return h;
    }
    u16 version_of(const String& name) {
        for (usize k = 0; k < Ftlx::dyn.libs.size(); ++k) {
            if (Ftlx::dyn.libs[k].object) continue;
            auto it = Ftlx::dyn.libs[k].defines.find(name);
            if (it == Ftlx::dyn.libs[k].defines.end()) continue;
            used[k] = 1;
            if (it->second.empty()) return 1;
            for (const Need& n : needs[k])
                if (n.version == it->second) return n.number;
            needs[k].push_back({it->second, ++last_version});
            return last_version;
        }
        return 1;
    }
    u64 func_addr(usize k) const {
        const IR::Function* f = ext(m).fns[k];
        return f && f->text_pos >= 0 ? x.image_base + x.text_off + u64(f->text_pos) : 0;
    }
    u64 symbol(const String& name, bool tls) {
        auto [it, fresh] = outside.try_emplace(name, u32(syms.size()));
        if (fresh) {
            syms.push_back({name, u8(!required.contains(name) ? 0x20 : global(tls ? 6 : 0)), 0, 0, version_of(name)});
            if (auto c = ext(m).foreign.canonical.find(name); c != ext(m).foreign.canonical.end())
                syms.back().info = global(2), syms.back().value = func_addr(c->second);
        }
        return u64(it->second) << 32;
    }
    // A thread-local's initial image exists twice: before the thread block and, for new threads, after it.
    void places(i32 g, u32 offset, auto&& each) const {
        each(x.at[g] + offset);
        if (m.globals[g].tls) each(x.at[g] + offset + x.tls_init + 64);
    }
    u64 here() {
        while (seg.size() % 8) seg.push_back(0);
        return addr + seg.size();
    }
    void put(auto... v) {
        ((seg.insert(seg.end(), reinterpret_cast<const u8*>(&v), reinterpret_cast<const u8*>(&v) + sizeof v)), ...);
    }
    u32 str(StringView s) {
        u32 at = u32(strs.size());
        strs += s, strs += '\0';
        return at;
    }

    // What this module defines.
    void definitions() {
        for (const auto& [name, k] : ext(m).exports)
            if (u64 a = func_addr(k)) syms.push_back({name, global(2), 1, a});
        for (const auto& [name, g] : ext(m).var_exports) {
            bool tls = m.globals[g].tls;
            syms.push_back(
                {name, global(tls ? 6 : 1), 2, tls ? x.at[g] - x.tls_start : x.at[g], 1, u64(m.globals[g].size)});
        }
        for (const auto& v : ext(m).foreign.vars) {
            const bool tls = m.globals[v.global].tls;
            const u64 at = x.at[v.global] + v.at;
            syms.push_back({v.name, global(tls ? 6 : 1), 2, tls ? at - x.tls_start : at, 1, v.size});
        }
        for (const auto& c : ext(m).foreign.copies) {
            relas.push_back({x.at[c.global], u64(syms.size()) << 32 | RelCopy, 0});
            for (const String& name : c.names)
                syms.push_back({name, global(1), 2, x.at[c.global], version_of(name), u64(m.globals[c.global].size)});
        }
        foreign_fixes(m, {x.image_base, x.image_base + x.text_off, x.thread_pointer, x.tls_start, 0, x.at, img.code}, image_at);
    }
    void relocations() {
        for (const Slot& s : ext(m).slots)
            if (x.live[s.global] && !s.optional) required.insert(s.symbol);
        for (u32 k = 1; k < syms.size(); ++k) outside.emplace(syms[k].name, k);
        if (loaded)
            for (usize i = 0; i < m.globals.size(); ++i) {
                const Global& g = m.globals[i];
                if (g.zero || !x.live[i]) continue;
                for (const Global::Reloc& r : g.relocs)
                    if (!from_outside(r))
                        places(i32(i), r.offset, [&](u64 at) {
                            u64 v;
                            std::memcpy(&v, image_at(at), 8);
                            relas.push_back({at, RelRelative, i64(v)});
                        });
            }
        for (const Slot& s : ext(m).slots) {
            if (!x.live[s.global]) continue;
            places(s.global, s.offset, [&](u64 at) {
                switch (s.kind) {
                    case Slot::Address: relas.push_back({at, symbol(s.symbol, false) | Rel64, s.addend}); break;
                    case Slot::Jump: relas.push_back({at, symbol(s.symbol, false) | RelJump, 0}); break;
                    case Slot::TlsModule:
                        relas.push_back({at, (s.own >= 0 ? 0 : symbol(s.symbol, true)) | RelDtpMod, 0});
                        break;
                    case Slot::TlsOffset:
                        if (s.own < 0) relas.push_back({at, symbol(s.symbol, true) | RelDtpOff, 0});
                        else {
                            u64 v = x.at[s.own] - x.tls_start;
                            std::memcpy(image_at(at), &v, 8);
                        }
                        break;
                    case Slot::TlsDescriptor:
                        relas.push_back({at, (s.own >= 0 ? 0 : symbol(s.symbol, true)) | RelTlsDesc,
                            s.own >= 0 ? i64(x.at[s.own] - x.tls_start) + s.addend : 0});
                        break;
                    default: break;
                }
            });
        }
    }
    void tables() {
        while ((x.tail_off + x.tail.size()) % 16) x.tail.push_back(0);
        off = x.tail_off + x.tail.size();
        addr = ((x.end + x.align - 1) & ~(x.align - 1)) + off % x.align;
        sym_addr = here();
        for (const Sym& s : syms) put(s.name.empty() ? 0u : str(s.name), s.info, u8{0}, s.section, s.value, s.size);
        hash_addr = here();
        {
            u32 n = u32(syms.size()), nb = n / 2 + 1;
            Vec<u32> bucket(nb, 0), chain(n, 0);
            for (u32 k = n; k-- > 1;) {
                u32 h = hash_of(syms[k].name);
                chain[k] = exchange(bucket[h % nb], k);
            }
            put(nb, n);
            for (u32 v : bucket) put(v);
            for (u32 v : chain) put(v);
        }
        rela_addr = here();
        std::ranges::stable_sort(relas, {}, [](const Rela& r) { return pair(r.info != RelRelative, r.at); });
        for (const Rela& r : relas) put(r.at, r.info, r.add);
        // (the array's own relocation is the last entry of the table)
        init_addr = Ftlx::dyn.shared ? here() + 24 : 0;
        if (Ftlx::dyn.shared) {
            u64 entry = x.text_off + u64(m.main->text_pos);
            relas.push_back({init_addr, RelRelative, i64(entry)});
            put(init_addr, u64{RelRelative}, entry, entry);
        }
    }
    // The libraries it needs, and which versions of their symbols.
    void libraries() {
        Vec<u32> sonames;
        for (usize k = 0; k < Ftlx::dyn.libs.size(); ++k) {
            const Ftlx::Library& l = Ftlx::dyn.libs[k];
            sonames.push_back(str(l.soname));
            if (!l.as_needed || used[k]) dyn.push_back({1, sonames[k]});
        }
        if (last_version > 1) {
            const u64 versym_addr = here();
            for (const Sym& s : syms) put(s.version);
            const u64 need_addr = here();
            u32 left = u32(std::ranges::count_if(needs, [](const auto& n) { return !n.empty(); }));
            dyn.insert(dyn.end(), {{0x6ffffff0, versym_addr}, {0x6ffffffe, need_addr}, {0x6fffffff, left}});
            for (usize k = 0; k < needs.size(); ++k) {
                if (needs[k].empty()) continue;
                const u32 n = u32(needs[k].size());
                put(u16{1}, u16(n), sonames[k], u32{16}, --left ? 16 + 16 * n : 0u);
                for (u32 j = 0; j < n; ++j)
                    put(hash_of(needs[k][j].version), u16{0}, needs[k][j].number, str(needs[k][j].version),
                        j + 1 < n ? 16u : 0u);
            }
        }
    }
    void dynamic_section() {
        if (Ftlx::dyn.shared && Ftlx::dyn.system) dyn.push_back({0x6ffffffb, 8});  // (never unloaded)
        frames_addr = frame_header(m, x, image_at, seg, addr), frames_end = addr + seg.size();
        interp_addr = addr + seg.size();
        if (program) seg.insert(seg.end(), interp.begin(), interp.end()), seg.push_back(0);
        if (!Ftlx::dyn.soname.empty()) dyn.push_back({14, str(Ftlx::dyn.soname)});
        if (!Ftlx::dyn.runpath.empty()) dyn.push_back({29, str(Ftlx::dyn.runpath)});
        str_addr = here();
        seg.insert(seg.end(), strs.begin(), strs.end());
        dyn_addr = here();
        dyn.insert(dyn.end(), {{4, hash_addr}, {5, str_addr}, {10, strs.size()}, {6, sym_addr}, {11, 24}});
        if (!relas.empty()) dyn.insert(dyn.end(), {{7, rela_addr}, {8, 24 * relas.size()}, {9, 24}});
        for (const auto [g, tag] : {Pair<i32, u64>{ext(m).foreign.init, 25}, {ext(m).foreign.fini, 26}})
            if (g >= 0) dyn.insert(dyn.end(), {{tag, x.at[g]}, {tag + 2, u64(m.globals[g].size)}});
        if (init_addr) dyn.insert(dyn.end(), {{25, init_addr}, {27, 8}});
        if (program) dyn.push_back({21, 0});  // (DT_DEBUG: where the loader tells a debugger of the libraries)
        dyn.push_back({0, 0});
        for (auto [tag, v] : dyn) put(tag, v);
        x.tail.insert(x.tail.end(), seg.begin(), seg.end());
    }
    // What the start code of ftlc's own programs reads: where the dynamic section is.
    void own_place() {
        for (const Slot& s : ext(m).slots) {
            if (!x.live[s.global] || s.kind < Slot::SelfDynamic) continue;
            u64 at = x.at[s.global];
            u64 v = s.kind == Slot::SelfDynamic ? dyn_addr - at : s.kind == Slot::SelfAddress ? at : x.tls_size;
            std::memcpy(image_at(at) + s.offset, &v, 8);
        }
    }
    void phdr(u32 type, u32 flags, u64 o, u64 a, u64 size, u64 align) {
        u16 n;
        std::memcpy(&n, &x.head[56], 2);
        for (usize k = 0; k < n; ++k) {
            u8* p = &x.head[64 + 56 * k];
            u32 t;
            std::memcpy(&t, p, 4);
            if (t != 0 && !(t == 2 && type == 2)) continue;
            u32 tf[] = {type, flags};
            u64 w[] = {o, a, a, size, size, align};
            std::memcpy(p, tf, 8), std::memcpy(p + 8, w, 48);
            return;
        }
        fatal("internal: no room for a program header");
    }
    void program_headers() {
        phdr(2, 6, off + (dyn_addr - addr), dyn_addr, 16 * dyn.size(), 8);
        if (program) {
            phdr(3, 4, off + (interp_addr - addr), interp_addr, interp.size() + 1, 1);
            const u64 entry = ext(m).start < 0 ? 0 : func_addr(usize(ext(m).start));
            if (!entry) fatal("--libc=system: the program has no 'main'");
            std::memcpy(&x.head[24], &entry, 8);
        }
        phdr(1, 6, off, addr, seg.size(), x.align);
        if (frames_addr) phdr(0x6474e550, 4, off + (frames_addr - addr), frames_addr, frames_end - frames_addr, 4);
        if (x.tls_size) phdr(7, 4, x.data_off + (x.tls_start - x.data_addr), x.tls_start, x.tls_size, x.tls_align);
    }
    // The existing ones, if any, then ours.
    void section_headers() {
        Vec<u8> table;
        String names(1, '\0');
        auto get = [&](usize at, auto& v) { std::memcpy(&v, &x.head[at], sizeof v); };
        u64 old_off;
        u16 old_n, old_str;
        get(40, old_off), get(60, old_n), get(62, old_str);
        auto section = [&](const char* name, u32 type, u64 flags, u64 a, u64 o, u64 size, u32 link, u32 info, u64 align,
                           u64 entry) {
            u32 at = u32(names.size());
            names += name, names += '\0';
            auto add = [&](auto... v) {
                ((table.insert(
                     table.end(), reinterpret_cast<const u8*>(&v), reinterpret_cast<const u8*>(&v) + sizeof v)),
                    ...);
            };
            add(at, type, flags, a, o, size, link, info, align, entry);
        };
        if (old_n) {
            const u8* old = x.tail.data() + (old_off - x.tail_off);
            table.assign(old, old + usize{old_n} * 64);
            // (FTLC's own .dynamic and .dynstr of a -pie image: replaced by ours)
            for (u32 k = 0; k < old_n; ++k)
                if (u8* s = &table[usize{k} * 64]; s[4] == 6) {
                    std::memset(&table[usize{s[40]} * 64 + 4], 0, 60);
                    std::memset(s + 4, 0, 60);
                }
            u64 o, n;
            std::memcpy(&o, old + usize{old_str} * 64 + 24, 8), std::memcpy(&n, old + usize{old_str} * 64 + 32, 8);
            const char* s = reinterpret_cast<const char*>(x.tail.data() + (o - x.tail_off));
            names.assign(s, s + n);
        } else {
            table.assign(64, 0);
            section(".text", 1, 6, x.image_base + x.text_off, x.text_off, img.code_size, 0, 0, 16, 0);
            section(".data", 1, 3, x.data_addr, x.data_off, x.tail_off - x.data_off, 0, 0, 8, 0);
        }
        const u32 first = u32(table.size() / 64);
        auto ours = [&](const char* name, u32 type, u64 flags, u64 a, u64 size, u32 link, u32 info, u64 entry) {
            section(name, type, flags, a, off + (a - addr), size, link, info, 8, entry);
        };
        ours(".dynsym", 11, 2, sym_addr, 24 * syms.size(), first + 1, 1, 24);
        ours(".dynstr", 3, 2, str_addr, strs.size(), 0, 0, 0);
        ours(".hash", 5, 2, hash_addr, rela_addr - hash_addr, first, 0, 4);
        ours(".rela.dyn", 4, 2, rela_addr, 24 * relas.size(), first, 0, 24);
        ours(".dynamic", 6, 3, dyn_addr, 16 * dyn.size(), first + 1, 0, 16);
        const u64 names_off = x.tail_off + x.tail.size();
        const u32 names_size = u32(names.size() + sizeof ".shstrtab.dyn");
        section(".shstrtab.dyn", 3, 0, 0, names_off, names_size, 0, 0, 1, 0);
        x.tail.insert(x.tail.end(), names.begin(), names.end());
        while ((x.tail_off + x.tail.size()) % 8) x.tail.push_back(0);
        const u64 table_off = x.tail_off + x.tail.size();
        x.tail.insert(x.tail.end(), table.begin(), table.end());
        auto patch = [&](usize at, auto v) { std::memcpy(&x.head[at], &v, sizeof v); };
        patch(40, table_off), patch(58, u16{64});
        patch(60, u16(table.size() / 64)), patch(62, u16(table.size() / 64 - 1));
    }
    void write() {
        definitions(), relocations(), tables(), libraries(), dynamic_section(), own_place(), program_headers(),
            section_headers();
    }
};

// -nostdlib: the program starts at the user's _start.
static void own_entry(const IR::Module& m, Vec<u8>& head, u64 text) {
    const isize start = ext(m).start;
    const IR::Function* f = start < 0 ? nullptr : ext(m).fns[usize(start)];
    if (!f || f->text_pos < 0) fatal("internal: '_start' was not written");
    const u64 entry = text + u64(f->text_pos);
    std::memcpy(&head[24], &entry, 8);
}

static void dynamic_segment(
    const LinkImage& img, const IR::Module& m, const DynamicImage& x, const std::function<u8*(u64)>& image_at) {
    if (Ftlx::dyn.none && !Ftlx::dyn.shared) own_entry(m, x.head, x.image_base + x.text_off);
    if (!Ftlx::dynamic_image) return;
    DynamicSegment<const std::function<u8*(u64)>&>{img, m, x, image_at}.write();
}
}
