// Apple's object files (Mach-O), rewritten as the ELF files they would be on ARM64 Linux, so that one link reads both.
// What differs: a section holds many functions or variables, each from its symbol on (here each gets a section of its own,
// and only what is needed is linked); a thread-local's name means its descriptor; and how to get through a function's
// frame stands in a compact form (here each function gets an entry in the form of .eh_frame).
#pragma once

namespace Ftl::Ftlx {

struct MachObjectReader {
    enum : u32 { Abs64 = 257, Abs32 = 258, Prel64 = 260, Prel32 = 261, Page = 275, Low12 = 277, Call = 283, GotPage = 311,
        GotLow12 = 312, GotPrel32 = 315, TlsOffset = 1029 };
    static constexpr u32 is_symbol = 1u << 31;  // in a Ref: one of the file's symbols, not a section
    static constexpr const char *functions = ".init_array", *variables = ".thread_vars", *frame = ".eh_frame.of";
    struct Part { u64 addr; u32 section; };  // of a Mach-O section, and the ELF section it becomes
    struct Section {
        StringView segment, name;
        u64 addr, size;
        u32 off, align, relocs, n_relocs, type, attributes;
        Vec<Part> parts = {};
        bool has(u64 at) const { return at >= addr && at - addr < size; }
        bool code() const { return attributes & 0x80000400; }
        bool tls() const { return type == 0x11 || type == 0x12; }
        bool empty() const { return type == 1 || type == 0xc || type == 0x12; }  // zeros, which aren't in the file
    };
    struct Symbol { StringView name; u8 type; u8 section; u16 desc; u64 value; };
    struct Ref { u32 symbol = 0; i64 addend = 0; };
    struct Reloc { u64 at; u32 type; Ref to; };

    const String& path;
    StringView o;
    String bytes;  // the new file: first a head, then the old file as it is, then what is new
    Vec<Section> sections;
    Vec<Symbol> symbols;
    Vec<Elf::Section> out = Vec<Elf::Section>(2);  // (the second one: names)
    Vec<Vec<Elf::Reloc>> relocs = Vec<Vec<Elf::Reloc>>(2);
    String names = String(1, '\0');

    [[noreturn]] void bad(const String& why) const { fatal("'%s': %s", path.c_str(), why.c_str()); }
    template <class T> T at(u64 k) const {
        if (k > o.size() || o.size() - k < sizeof(T)) bad("damaged object file");
        return get_le<T>(o, k);
    }
    static StringView until0(StringView s) { return s.substr(0, s.find('\0')); }

    explicit MachObjectReader(const String& p, StringView object) : path(p), o(object), bytes(64, '\0') {
        bytes += o;
        const u32 commands = at<u32>(16);
        const bool divided = at<u32>(24) & 0x2000;  // (.subsections_via_symbols)
        u64 k = 32;
        for (u32 n = 0; n < commands; ++n) {
            const u32 kind = at<u32>(k), size = at<u32>(k + 4);
            if (size < 8) bad("damaged load commands");
            if (kind == 0x19) read_sections(k);
            if (kind == 2) read_symbols(k);
            if (kind == 0x32 && at<u32>(k + 8) != dyn.platform) bad("made for another system than this program (macOS, iOS or its simulator)");
            k += size;
        }
        divide(divided);
        for (const Section& s : sections)
            if (!s.parts.empty())
                for (const Reloc& r : relocations(s)) add(part(s, r.at), r);
        frames();
    }

    void read_sections(u64 k) {
        for (u32 n = at<u32>(k + 64); n; --n, k += 80) {
            const u64 h = k + 72;
            const u32 flags = at<u32>(h + 64);
            sections.push_back({until0(o.substr(h + 16, 16)), until0(o.substr(h, 16)), at<u64>(h + 32), at<u64>(h + 40),
                at<u32>(h + 48), at<u32>(h + 52), at<u32>(h + 56), at<u32>(h + 60), flags & 255, flags & ~255u});
            const Section& s = sections.back();
            if (!s.empty() && (s.off > o.size() || s.size > o.size() - s.off)) bad("damaged section headers");
            if (s.align > 15) bad("damaged section headers");
        }
    }
    void read_symbols(u64 k) {
        const u64 table = at<u32>(k + 8), n = at<u32>(k + 12), text = at<u32>(k + 16), size = at<u32>(k + 20);
        if (text > o.size() || size > o.size() - text) bad("damaged string table");
        for (u64 i = 0; i < n; ++i) {
            const u64 s = table + 16 * i;
            const u32 name = at<u32>(s);
            if (name > size) bad("damaged string table");
            symbols.push_back({until0(o.substr(text + name, size - name)), at<u8>(s + 4), at<u8>(s + 5), at<u16>(s + 6),
                at<u64>(s + 8)});
            const Symbol& x = symbols.back();
            if (stands(x) && (!x.section || x.section > sections.size())) bad("damaged symbol table");
        }
    }
    static bool stands(const Symbol& s) { return !(s.type & 0xe0) && (s.type & 0x0e) == 0x0e; }  // in a section

    u32 new_section(const char* name, u32 type, u64 flags, u64 off, u64 size, u64 align, u32 info = 0) {
        out.push_back({u32(names.size()), type, flags, 0, off, size, 0, info, align, 0}), names += name, names += '\0';
        relocs.emplace_back();
        return u32(out.size() - 1);
    }
    void divide(bool at_symbols) {
        Vec<Vec<u64>> cuts(sections.size());
        Vec<Vec<u64>> kept(sections.size());
        for (const Symbol& s : symbols) {
            if (!stands(s)) continue;
            if (!(s.desc & 0x200)) cuts[s.section - 1].push_back(s.value);
            if (s.desc & 0x20) kept[s.section - 1].push_back(s.value);
        }
        for (usize k = 0; k < sections.size(); ++k) {
            Section& s = sections[k];
            const bool debug = s.attributes & 0x02000000 || s.segment == "__DWARF" || s.segment == "__LLVM" || s.segment == "__LD";
            if (debug || s.name == "__eh_frame" || !s.size) continue;
            if (s.name.starts_with("__objc_") || s.name.starts_with("__swift"))
                bad("Objective-C and Swift aren't supported (section " + String(s.name) + ")");
            if (s.type == 0xa || s.type == 0xd || s.type == 0x15) bad("section " + String(s.name) + ": not supported");
            const bool starts = s.type == 9, vars = s.type == 0x13;
            Vec<u64>& c = cuts[k];
            if (!at_symbols || starts || vars) c.clear();
            for (u64 v = s.addr; vars && v < s.addr + s.size; v += 24) c.push_back(v);
            c.push_back(s.addr);
            std::ranges::sort(c), c.erase(std::ranges::unique(c).begin(), c.end());
            if (c[0] != s.addr || c.back() > s.addr + s.size) bad("damaged symbol table");
            const bool constant = s.segment != "__DATA" || s.name == "__const";
            const u64 flags = Elf::Alloc | (s.code() ? Elf::Exec : s.tls() ? Elf::Write | Elf::Tls : constant ? 0 : Elf::Write)
                | (s.attributes & 0x10000000 ? Elf::Retain : 0);
            for (usize i = 0; i < c.size(); ++i) {
                const u64 from = c[i] - s.addr, end = i + 1 < c.size() ? c[i + 1] - s.addr : s.size, most = u64{1} << s.align;
                const u32 x = new_section(starts ? functions : vars ? variables : ".part",
                    starts ? Elf::InitArray : s.empty() ? Elf::Nobits : Elf::Progbits, flags, 64 + s.off + from, end - from,
                    from ? min(most, from & -from) : most);
                s.parts.push_back({c[i], x});
            }
            for (u64 v : kept[k]) out[part(s, v)].flags |= Elf::Retain;
        }
    }
    static u32 part(const Section& s, u64 addr) {
        auto it = std::ranges::upper_bound(s.parts, addr, {}, &Part::addr);
        return (it == s.parts.begin() ? it : it - 1)->section;
    }
    static u64 start(const Section& s, u64 addr) {
        auto it = std::ranges::upper_bound(s.parts, addr, {}, &Part::addr);
        return (it == s.parts.begin() ? it : it - 1)->addr;
    }
    Ref address(u64 v) const {
        for (const Section& s : sections)
            if (!s.parts.empty() && s.has(v)) return {part(s, v), i64(v - start(s, v))};
        bad("damaged relocations");
    }
    Ref symbol(u32 k, i64 addend) const {
        if (k >= symbols.size()) bad("damaged relocations");
        // (the assembler's own name for where a section begins: what is meant is what stands at the address)
        if (const Symbol& s = symbols[k]; stands(s) && s.name.starts_with("ltmp") && sections[s.section - 1].has(s.value + u64(addend)))
            return address(s.value + u64(addend));
        return {is_symbol | k, addend};
    }
    void add(u32 to, const Reloc& r, u64 from = 0) {
        for (const Section& s : sections)
            if (!from && !s.parts.empty() && s.has(r.at)) from = start(s, r.at);
        relocs[to].push_back({r.at - from, r.type, r.to.symbol, r.to.addend});
    }

    // What the relocations of a section say, in ELF's words.
    Vec<Reloc> relocations(const Section& s) {
        Vec<Reloc> list;
        i64 more = 0;  // the addend that a relocation of its own says for the next one
        for (u32 k = 0; k < s.n_relocs; ++k) {
            const u32 off = at<u32>(s.relocs + 8 * k), info = at<u32>(s.relocs + 8 * k + 4);
            const u32 number = info & 0xffffff, size = 1u << (info >> 25 & 3), kind = info >> 28;
            const bool distance = info >> 24 & 1, named = info >> 27 & 1;
            if (kind == 10) {
                more = i32(number << 8) >> 8;
                continue;
            }
            if (off >= s.size || s.size - off < size || s.empty()) bad("damaged relocations");
            const u64 here = s.addr + off;
            const i64 there = size == 8 ? at<i64>(s.off + off) : size == 4 ? i64(at<i32>(s.off + off)) : 0;
            auto put = [&](u32 type, Ref to) { list.push_back({here, type, to}), more = 0; };
            auto code = [&](u32 type) {
                if (!named) bad("damaged relocations");
                put(type, symbol(number, more));
            };
            switch (kind) {
                case 0:
                    if (size < 4) bad("a relocation of " + std::to_string(size) + " bytes: not supported");
                    if (const Ref to = named ? symbol(number, there) : address(u64(there)); s.type == 0x13 && is_tls(to)) put(TlsOffset, to);
                    else put(size == 8 ? Abs64 : Abs32, to);
                    break;
                case 1: {  // the distance from this symbol to that of the next one
                    const u32 next = ++k < s.n_relocs ? at<u32>(s.relocs + 8 * k + 4) : 0;
                    if (!named || !(next >> 27 & 1) || next >> 28 || number >= symbols.size() || size < 4) bad("damaged relocations");
                    const Symbol& from = symbols[number];
                    if (!stands(from) || &sections[from.section - 1] != &s || (!s.parts.empty() && part(s, from.value) != part(s, here)))
                        between(s, off, size, from, next & 0xffffff, there);
                    else put(size == 8 ? Prel64 : Prel32, symbol(next & 0xffffff, there + i64(here - from.value)));
                    break;
                }
                case 2: code(Call); break;
                case 3: code(Page); break;
                case 4: code(Low12); break;
                case 5: case 8: code(GotPage); break;  // (a thread-local's name means its descriptor)
                case 6: case 9: code(GotLow12); break;
                case 7:
                    if (!distance || size != 4 || !named) bad("relocation 7 in this form: not supported");
                    put(GotPrel32, symbol(number, 0));  // (what the assembler leaves in the place means nothing)
                    break;
                default: bad("relocation " + std::to_string(kind) + ": FTLC doesn't know this kind");
            }
        }
        return list;
    }
    bool is_tls(Ref r) const {
        if (!(r.symbol & is_symbol)) return out[r.symbol].flags & Elf::Tls;
        const Symbol& s = symbols[r.symbol & ~is_symbol];
        return stands(s) && sections[s.section - 1].tls();
    }
    // A distance between two places elsewhere, which is known if both stand in one part.
    void between(const Section& s, u32 off, u32 size, const Symbol& from, u32 number, i64 more) {
        if (number >= symbols.size()) bad("damaged relocations");
        const Symbol& to = symbols[number];
        if (!stands(from) || !stands(to) || from.section != to.section
            || part(sections[from.section - 1], from.value) != part(sections[to.section - 1], to.value))
            bad("it asks for the distance from '" + String(from.name) + "' to '" + String(to.name) + "': not supported");
        const u64 v = to.value - from.value + u64(more);
        std::memcpy(bytes.data() + 64 + s.off + off, &v, size);
    }

    // The entries of .eh_frame, each with its own head: {its bytes, where it refers to}. A function refers to its own.
    struct Entry { String b; Vec<Elf::Reloc> refs = {}; };
    static void number(String& to, u64 v, usize n) {
        for (usize k = 0; k < n; ++k) to += char(v >> 8 * k);
    }
    void finish(Entry& e, usize second, Ref function) {  // (the second part begins there)
        while (e.b.size() % 8) e.b += '\0';
        const u32 size = u32(e.b.size() - second - 4);
        std::memcpy(e.b.data() + second, &size, 4);
        const u32 x = new_section(frame, Elf::Progbits, Elf::Alloc, bytes.size(), e.b.size(), 8);
        bytes += e.b, relocs[x] = std::move(e.refs);
        const u32 of = function.symbol & is_symbol ? in_part(symbols[function.symbol & ~is_symbol]) : function.symbol;
        if (!of) bad("damaged unwind table");
        relocs[of].push_back({0, 0, x, 0});
    }
    u32 in_part(const Symbol& s) const { return stands(s) ? part(sections[s.section - 1], s.value) : 0; }
    Ref own(Ref r) const {  // (this file's function, not the one of its name that the link chooses)
        if (!(r.symbol & is_symbol)) return r;
        const Symbol& s = symbols[r.symbol & ~is_symbol];
        if (!stands(s)) bad("damaged unwind table");
        return {in_part(s), r.addend + i64(s.value - start(sections[s.section - 1], s.value))};
    }
    void frames() {
        UnorderedSet<u64> done;
        auto place_of = [&](Ref r) { return u64(r.symbol) << 32 | u32(r.addend); };
        for (const Section& s : sections) {
            if (s.name != "__eh_frame") continue;
            const Vec<Reloc> list = relocations(s);
            for (u64 k = 0; k + 8 <= s.size;) {
                const u64 f = s.off + k, size = u64{at<u32>(f)} + 4, back = at<u32>(f + 4);
                if (size == 4) break;
                if (size > s.size - k) bad("damaged unwind table");
                if (!back) {
                    k += size;
                    continue;
                }
                if (back > k + 4 || size < 25) bad("damaged unwind table");
                const u64 c = k + 4 - back, head = u64{at<u32>(s.off + c)} + 4;
                if (head > s.size - c) bad("damaged unwind table");
                const StringView form = until0(o.substr(s.off + c + 9, head - 9));
                if (form != "zR" && form != "zPLR" && form != "") bad("an unwind table in the form '" + String(form) + "': not supported");
                Entry e{String(o.substr(s.off + c, head)) + String(o.substr(f, size))};
                const u32 to_head = u32(head + 4);
                std::memcpy(e.b.data() + head + 4, &to_head, 4);
                Ref function;
                for (const Reloc& r : list) {
                    const u64 v = r.at - s.addr;
                    if (v >= c && v < c + head) e.refs.push_back({v - c, r.type, r.to.symbol, r.to.addend});
                    if (v < k || v >= k + size) continue;
                    const Ref to = v == k + 8 ? function = own(r.to) : r.to;
                    e.refs.push_back({v - k + head, r.type, to.symbol, to.addend});
                }
                auto known = [&](u64 v) {  // (a distance that the assembler has worked out)
                    const Ref to = address(s.addr + v + u64(at<i64>(s.off + v)));
                    e.refs.push_back({v - k + head, Prel64, to.symbol, to.addend});
                    return to;
                };
                auto said = [&](u64 v) { return any_of(e.refs, [&](const Elf::Reloc& r) { return r.at == v - k + head; }); };
                if (!said(k + 8)) function = known(k + 8);
                if (form == "zPLR" && size >= 33 && at<i64>(f + 25) && !said(k + 25)) known(k + 25);
                done.insert(place_of(function));
                finish(e, head, function);
                k += size;
            }
        }
        for (const Section& s : sections) {
            if (s.name != "__compact_unwind") continue;
            const Vec<Reloc> list = relocations(s);
            for (u64 k = 0; k + 32 <= s.size; k += 32) {
                Ref function, personality, lsda;
                for (const Reloc& r : list)
                    if (const u64 v = r.at - s.addr - k; v < 32) (!v ? function : v == 16 ? personality : lsda) = r.to;
                const u32 size = at<u32>(s.off + k + 8), how = at<u32>(s.off + k + 12);
                function = own(function);
                if (!how || (how >> 24 & 15) == 3 || done.contains(place_of(function))) continue;
                compact(function, size, how, personality, lsda);
            }
        }
    }
    // The compact form: either no frame and a size of the stack, or x29 and x30 with pairs of saved registers below.
    void compact(Ref function, u32 size, u32 how, Ref personality, Ref lsda) {
        Entry e;
        String& b = e.b;
        const bool with = personality.symbol;
        number(b, with ? 32 : 24, 4), number(b, 0, 4);
        if (with) {
            b += StringView("\1zPLR\0\1\x78\x1e\7\x9b", 11);
            e.refs.push_back({b.size(), GotPrel32, personality.symbol, 0}), number(b, 0, 4), b += "\x10\x10\x0c\x1f";
        } else b += StringView("\1zR\0\1\x78\x1e\1\x10\x0c\x1f", 11);
        b.resize(with ? 36 : 28, '\0');  // (first the stack pointer: the end of the frame is 0 bytes from it)
        const usize second = b.size();
        number(b, 0, 4), number(b, second + 4, 4);
        e.refs.push_back({b.size(), Prel64, function.symbol, function.addend});
        number(b, 0, 8), number(b, size, 8), b += char(with ? 8 : 0);
        if (with) {
            if (lsda.symbol) e.refs.push_back({b.size(), Prel64, lsda.symbol, lsda.addend});
            number(b, 0, 8);
        }
        const u32 form = how >> 24 & 15;  // (the other bits are for the linker)
        if (form == 4) {
            b += "\x0c\x1d\x10\x9e\1\x9d\2";
            char slot = 3;
            for (u32 k = 0; k < 5; ++k)
                for (u32 r = 19 + 2 * k; how >> k & 1 && r < 21 + 2 * k; ++r) b += char(0x80 | r), b += slot++;
            for (u32 k = 0; k < 4; ++k)
                for (u32 r = 72 + 2 * k; how >> (8 + k) & 1 && r < 74 + 2 * k; ++r) b += '\5', b += char(r), b += slot++;
        } else if (form == 2) {
            b += '\x0e';
            for (u32 v = (how >> 12 & 0xfff) * 16;; v >>= 7) {
                b += char(v < 128 ? v : v | 128);
                if (v < 128) break;
            }
        } else bad("a function's unwinding in a form FTLC doesn't know");
        finish(e, second, function);
    }

    // The ELF file. Its symbols: one for each section, then the old ones.
    String write() {
        const u32 first = u32(out.size());
        auto append = [&](StringView b) {
            while (bytes.size() % 8) bytes += '\0';
            bytes += b;
            return u64(bytes.size() - b.size());
        };
        String table, wide, text(1, '\0');
        auto symbol = [&](StringView name, u8 info, u8 other, u32 section, u64 value, u64 size) {
            const bool real = section < first;
            put_le(table, u32(name.empty() ? 0 : text.size())), put_le(table, info), put_le(table, other);
            put_le(table, u16(real ? 0xffff : section)), put_le(table, value), put_le(table, size);
            put_le(wide, real ? section : 0);
            if (!name.empty()) text += name, text += '\0';
        };
        for (u32 k = 0; k < first; ++k) symbol("", Elf::SectionSym, 0, k, 0, 0);
        for (const Symbol& s : symbols) {
            const bool global = s.type & 1, weak = s.desc & 0x80;
            const StringView name = global && s.name.starts_with('_') ? s.name.substr(1) : s.name;
            const u8 bind = !global ? Elf::Local : Elf::Global;
            if (s.type & 0xe0) symbol("", 0, 0, 0, 0, 0);
            else if (!(s.type & 0x0e)) {
                if (s.value) symbol(name, bind << 4 | Elf::Object, 0, Elf::Common, u64{1} << (s.desc >> 8 & 15), s.value);
                else symbol(name, (s.desc & 0x40 ? Elf::Weak : Elf::Global) << 4, 0, 0, 0, 0);
            } else if ((s.type & 0x0e) == 2) symbol(name, bind << 4, 0, Elf::Absolute, s.value, 0);
            else if (!stands(s)) bad("damaged symbol table");
            else if (const Section& in = sections[s.section - 1]; in.parts.empty()) symbol("", 0, 0, 0, 0, 0);
            else {
                const u32 k = part(in, s.value);
                const u64 off = s.value - start(in, s.value);
                const bool hidden = s.type & 0x10 || (weak && s.desc & 0x40);  // (the second: each file may keep its own)
                symbol(name, u8((global && weak ? u8(Elf::Weak) : bind) << 4 | (in.code() ? Elf::Func : Elf::Object)),
                    hidden ? 2 : 0, k, off, out[k].size - min(off, out[k].size));
            }
        }
        for (u32 k = 0; k < first; ++k) {
            if (relocs[k].empty()) continue;
            for (Elf::Reloc& r : relocs[k])
                if (r.symbol & is_symbol) r.symbol = first + (r.symbol & ~is_symbol);
            const u64 size = relocs[k].size() * sizeof(Elf::Reloc);
            new_section(".rela", Elf::Rela, 0, append({reinterpret_cast<const char*>(relocs[k].data()), size}), size, 8, k);
        }
        const u32 strings = new_section(".strtab", 3, 0, append(text), text.size(), 1);
        new_section(".symtab", Elf::Symtab, 0, append(table), table.size(), 8), out.back().link = strings;
        new_section(".symtab_shndx", Elf::SymtabShndx, 0, append(wide), wide.size(), 4);
        out[1] = {0, 3, 0, 0, append(names), names.size(), 0, 0, 1, 0};
        out[0].size = out.size();
        const u64 headers = append({reinterpret_cast<const char*>(out.data()), out.size() * sizeof(Elf::Section)});
        auto set = [&](usize to, auto v) { std::memcpy(bytes.data() + to, &v, sizeof v); };
        std::memcpy(bytes.data(), "\x7f" "ELF\x02\x01\x01", 7);
        set(16, u16(1)), set(18, elf_machine), set(20, u32(1)), set(40, headers), set(52, u16(64)), set(58, u16(64)), set(62, u16(1));
        return std::move(bytes);
    }
};

// The part for ARM64 of a file for several processors.
inline StringView mach_arm64(StringView f) {
    auto be = [&](usize at) { return std::byteswap(get_le<u32>(f, at)); };
    if (f.size() < 8 || be(0) != 0xcafebabe) return f;
    for (u32 k = 0, n = be(4); k < n && 28 + 20 * u64{k} <= f.size(); ++k)
        if (const usize at = 8 + 20 * usize{k}; be(at) == 0x0100000c && !(be(at + 4) & 0xff)) {  // (not arm64e)
            const u64 from = be(at + 8), size = be(at + 12);
            return from <= f.size() && size <= f.size() - from ? f.substr(from, size) : StringView();
        }
    return {};
}
inline bool is_mach_object(StringView d) {  // (ftlc's with the source have only a section FTLC)
    return d.size() >= 64 && get_le<u32>(d, 0) == 0xfeedfacf && get_le<u32>(d, 4) == 0x0100000c && get_le<u32>(d, 12) == 1
        && d.substr(40, 5) != StringView("FTLC\0", 5);
}
inline bool read_mach_objects(const String& path, StringView whole, Vec<ForeignObject>& to) {
    const StringView d = mach_arm64(whole);
    if (is_mach_object(d)) return to.push_back({path, *new String(MachObjectReader(path, d).write()), false}), true;
    if (!d.starts_with("!<arch>\n")) return false;
    const usize before = to.size();
    members(d, [&](StringView name, StringView body, StringView head) {
        if (head.starts_with("#1/")) {  // (a long name stands before the file)
            const usize n = min<usize>(std::strtoull(String(head.substr(3, 13)).c_str(), nullptr, 10), body.size());
            name = MachObjectReader::until0(body.substr(0, n)), body.remove_prefix(n);
        }
        if (!is_mach_object(body)) return;
        const String shown = path + "(" + String(name.substr(0, name.find(' '))) + ")";
        to.push_back({shown, *new String(MachObjectReader(shown, body).write()), true});
    });
    return to.size() > before;
}

}
