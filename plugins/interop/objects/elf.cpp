// The .o file as an ELF object. With --libc=system every linker for x86-64 Linux can link it; with
// ftlc's own C library only ftlc, which has that.
// The code is laid out as for a program (Image::append); what the ELF writer would fill in becomes a relocation.

struct ElfObject {
    enum Kind : u8 { None, Text, Rodata, Relro, Data, Bss, Tdata, Tbss, Frames, Init, InitFirst, Info, Kinds };
    enum : u32 { Rel64 = 1, RelPc32 = 2, RelPlt32 = 4, RelTlsGd = 19, RelPc64 = 24 };
    using Elf = Ftlx::Elf;
    // The first ones are what many things share (strings, frames), one of each kind; then each function and variable
    // has its own, as with gcc's -ffunction-sections and -fdata-sections: a link can leave out what nobody needs.
    struct Section {
        Kind kind;
        u64 size = 0, align = 1;
        const u8* data = nullptr;  // null: in bytes
        Vec<u8> bytes = {};
    };
    struct Place {
        u32 section = None;
        u64 at = 0;
    };
    struct SectionReloc {
        u32 section;
        Elf::Reloc r;
    };
    struct Piece {
        u64 from, to;  // in the image
        u32 section;
    };
    struct Symbol {
        u32 name;
        u8 info, other;
        u32 section;
        u64 value, size;
    };

    IR::Module& m;
    Image& img;
    const Vec<Function*>& funcs;
    const Vec<u8>& live;
    const String& info;  // for ftlc's link (Ftlx::ObjectHead)
    Vec<Section> sections;
    Vec<SectionReloc> relocs;
    Vec<Piece> pieces;  // of the code, in its order
    Vec<Place> global_at, string_at;
    Vec<Symbol> locals, globals;
    String names = String(1, '\0');
    UnorderedMap<String, u32> global_symbol;             // its number among the global ones
    UnorderedMap<const Function*, String>
        outside;  // the function that stands for another file's: the name it has there
    UnorderedMap<const Function*, String>
        replaceable;  // a function that other files may have too: the link chooses one
    UnorderedMap<i32, i32> tls_slots;  // a slot for a thread-local's address -> its number in ModuleExt::slots
    UnorderedMap<i32, u32> tls_symbol;
    UnorderedSet<i32> slot_data, read_by_code;

    // Names with two underscores and ftl are the file's own start code: every file has them. Local symbols, which
    // ftlc's link knows (Ftlx::object_own_name).
    static bool own_name(StringView n) { return n.starts_with("__ftl_x_") || n == "_ftlx_init"; }
    static String shown(StringView n) { return n == "_ftlx_main" ? String("main") : Ftlx::object_name(n, '@', '#'); }

    u32 name(StringView n) {
        const u32 at = u32(names.size());
        names += n, names += '\0';
        return at;
    }
    // Global symbols come after the local ones, whose number isn't known yet: marked by the highest bit until write().
    static constexpr u32 global_bit = 1u << 31;
    u32 symbol(const String& n) {
        auto [it, fresh] = global_symbol.try_emplace(n, u32(globals.size()));
        if (fresh) {
            // (a static link takes the calls for thread-locals out, and its C library doesn't have the function)
            const bool weak = ext(m).optional.contains(n) || (Ftlx::dyn.system && n == "__tls_get_addr");
            globals.push_back({name(shown(n)), u8((weak ? Elf::Weak : Elf::Global) << 4), 0, 0, 0, 0});
        }
        return it->second | global_bit;
    }
    void define(const String& n, Place p, u8 type, u64 bytes) {
        Symbol& s = globals[symbol(n) & ~global_bit];
        s.info = u8((ext(m).weak.contains(n) ? Elf::Weak : Elf::Global) << 4 | type);
        s.other = ext(m).hidden.contains(n) ? 2 : 0;
        define_in(s, p, bytes);
    }
    static void define_in(Symbol& s, Place p, u64 bytes) { s.section = p.section, s.value = p.at, s.size = bytes; }
    void relocate(Place at, u32 type, u32 symbol, i64 addend) {
        relocs.push_back({at.section, {at.at, type, symbol, addend}});
    }
    void relocate(Place at, u32 type, Place to, i64 addend) {
        if (to.section == None) fatal("internal: an object file refers to something that isn't in it");
        relocate(at, type, to.section, addend + i64(to.at));  // (the first local symbols are the sections, by number)
    }
    Place put(Kind k, const u8* data, u64 n, u64 al) {
        Section& s = sections[k];
        s.align = max(s.align, al);
        s.size = (s.size + al - 1) / al * al;
        const Place p{k, s.size};
        s.size += n;
        s.bytes.resize(p.at), s.bytes.insert(s.bytes.end(), data, data + n);
        return p;
    }
    // Where a place in the image's code is in the file.
    Place code(i64 at) const {
        auto it = std::ranges::upper_bound(pieces, u64(at), {}, &Piece::from);
        if (at < 0 || it == pieces.begin() || u64(at) >= (--it)->to)
            fatal("internal: an object file refers to code that isn't in it");
        return {it->section, u64(at) - it->from};
    }

    void lay_out() {
        // (with frames a call goes through the file's own function, which the other file's exception is caught by:
        // library_exceptions/throw.cpp)
        for (const auto& [f, n] : ext(m).imports)
            if (ext(m).frames.empty() || n == "__tls_get_addr") outside.emplace(f, n);
        for (u32 k = 0; k < Kinds; ++k) sections.push_back({Kind(k)});
        for (Function* f : funcs) {
            if (outside.contains(f)) continue;
            FuncCode& c = *static_cast<FuncCode*>(f->code);
            const u64 al = max<u64>({c.line_aligned ? 64u : 16u, f->align, 1u});
            while (img.a.code.size() % max<u64>(al, 64))
                img.a.code.push_back(0xCC);  // (between the pieces: not written)
            const u64 from = img.a.code.size();
            img.append(f, c);
            if (img.a.code.size() == from) continue;  // (the same code as another's)
            pieces.push_back({from, img.a.code.size(), u32(sections.size())});
            sections.push_back({Text, img.a.code.size() - from, al});
        }
        for (const Ftlx::Slot& s : ext(m).slots) slot_data.insert(s.global);
        for (i32 k = 0; const Ftlx::Slot& s : ext(m).slots) {
            if (s.kind == Ftlx::Slot::TlsModule) tls_slots[s.global] = k;
            ++k;
        }
        string_at.resize(m.strings.size()), global_at.resize(m.globals.size());
        for (usize i = 0; i < m.globals.size(); ++i) {
            const Global& g = m.globals[i];
            if ((i < live.size() && !live[i]) || i32(i) == img.link.tcb || tls_slots.contains(i32(i))) continue;
            const Kind s = g.tls     ? (g.zero ? Tbss : Tdata)
                : g.zero    ? Bss
                : !g.readonly && !slot_data.contains(i32(i)) ? Data
                : g.relocs.empty() ? Rodata : g.readonly ? Relro : Data;
            global_at[i] = {u32(sections.size())};
            sections.push_back({s, g.zero ? g.size : g.data.size(), max<u32>(g.align, 1), g.data.data()});
        }
    }
    Place string(i32 k) {
        Place& p = string_at[usize(k)];
        if (const String& s = m.strings[usize(k)]; p.section == None)
            p = put(Rodata, reinterpret_cast<const u8*>(s.c_str()), s.size() + 1, 1);
        return p;
    }
    const Function* run_first = nullptr;
    void start_function(StringView n, const Function* f) {
        define_in(locals.emplace_back(Symbol{name(n), Elf::Func}), code(f->text_pos), 0);
    }
    void name_things() {
        for (const Function* f : funcs)  // (for nm, debuggers and profilers)
            if (f->text_pos >= 0)
                define_in(locals.emplace_back(Symbol{name(f->name), Elf::Func}), code(f->text_pos),
                    static_cast<const FuncCode*>(f->code)->a.code.size());
        for (const auto& [n, k] : ext(m).exports) {
            const Function* f = ext(m).fns[k];
            if (!f) continue;
            if (own_name(n)) {
                start_function(n, f);
                if (n == "__ftl_x_std_init" && Ftlx::dyn.system) run_first = f;
                continue;
            }
            define(n, code(f->text_pos), Elf::Func, static_cast<const FuncCode*>(f->code)->a.code.size());
            // (another file's whole-object destructor can't be asked to leave the virtual bases alone)
            if (ext(m).weak.contains(n) && !ext(m).hidden.contains(n) && !ext(m).two_in_one.contains(n)) replaceable.emplace(f, n);
        }
        if (m.main) start_function("_ftlx_init", m.main);
        for (const auto& [n, g] : ext(m).var_exports)
            if (!own_name(n))
                define(n, global_at[usize(g)], m.globals[usize(g)].tls ? Elf::TlsSym : Elf::Object,
                    m.globals[usize(g)].size);
    }

    void function(Place at, u32 type, const Function* f, i64 addend) {
        for (const auto* names : {&outside, &replaceable})
            if (auto it = names->find(f); it != names->end()) return relocate(at, type, symbol(it->second), addend);
        if (f->text_pos < 0) fatal("internal: '{}' isn't in the object file", f->name);
        relocate(at, type, code(f->text_pos), addend);
    }
    u32 thread_local_symbol(i32 slot) {
        const Ftlx::Slot& s = ext(m).slots[usize(tls_slots.find(slot)->second)];
        if (s.own < 0) {
            const u32 n = symbol(s.symbol);
            globals[n & ~global_bit].info |= Elf::TlsSym;
            return n;
        }
        auto [it, fresh] = tls_symbol.try_emplace(s.own, u32(locals.size()) + u32(sections.size()));
        const Place p = global_at[usize(s.own)];
        if (fresh)
            locals.push_back(
                {name(m.globals[usize(s.own)].name), Elf::TlsSym, 0, p.section, p.at, m.globals[usize(s.own)].size});
        return it->second;
    }

    void code_relocations() {
        UnorderedSet<u32> tls_calls;
        for (const Reloc& r : img.link.relocs) {
            const Place at = code(r.at);
            // (a distance inside of one piece is known)
            auto distance = [&](i64 to, u32 type, i64 addend) {
                const Place p = code(to);
                if (p.section != at.section) return relocate(at, type, p, addend);
                const i64 v = i64(p.at) + addend - i64(at.at);
                std::memcpy(img.a.code.data() + r.at, &v, type == RelPc64 ? 8 : 4);
            };
            switch (r.kind) {
                case RelocKind::CallRel32:
                    if (tls_calls.contains(r.at)) relocate(at, RelPlt32, symbol("__tls_get_addr"), -4);
                    else function(at, RelPlt32, r.func, -4);
                    break;
                case RelocKind::Rel32:
                    if (!r.is_string
                        && tls_slots.contains(r.index)) {  // (tls_call in objects/object.cpp: the ABI's sequence)
                        relocate(at, RelTlsGd, thread_local_symbol(r.index), -4);
                        tls_calls.insert(r.at + 8);
                    } else {
                        if (!r.is_string) read_by_code.insert(r.index);
                        relocate(at, RelPc32, r.is_string ? string(r.index) : global_at[usize(r.index)], r.addend - 4);
                    }
                    break;
                case RelocKind::CallRel32Off: distance(r.func->text_pos, RelPc32, r.addend - 4); break;
                case RelocKind::TableRel32: distance(r.func->table_pos, RelPc32, -4); break;
                case RelocKind::FuncTable64:
                    distance(r.func->text_pos, RelPc64, i64(r.at) - r.addend);
                    break;  // (from the table's start)
                default:
                    fatal("an object file for other linkers can't have this yet: a reference of kind {} in the code",
                        int(r.kind));
            }
        }
        for (const Piece& p : pieces) sections[p.section].data = img.a.code.data() + p.from;
    }
    // The frame table (gnu_frame_table in library_exceptions/throw.cpp) once more as .eh_frame. The one in the data
    // stays: __ftl_x_e_ours reads it, and it has absolute addresses, which a section that can't be written may not
    // have.
    void frames(i32 table) {
        const Global& g = m.globals[usize(table)];
        const Place p = put(Frames, g.data.data(), g.data.size() - 8,
            8);  // (without the word that ends it: other files' frames follow)
        // The head is another: the personality through a word (0x9c), the LSDA and the code as distances of 8 bytes
        // (0x1c). Its augmentation's length is one byte here: GNU ld doesn't take it with more.
        static constexpr u8 head[48] = {44, 0, 0, 0, 0, 0, 0, 0, 1, 'z', 'P', 'L', 'R', 0, 1, 0x78, 16, 11, 0x9c, 0, 0,
            0, 0, 0, 0, 0, 0, 0x1c, 0x1c, 0x0c, 6, 16, 0x86, 2, 0x90, 1};
        static constexpr u32 personality_at = 19;
        std::memcpy(sections[Frames].bytes.data() + p.at, head, sizeof head);
        for (const Global::Reloc& r : g.relocs) {
            const Place at{Frames, p.at + r.offset};
            if (r.global_index >= 0) relocate(at, RelPc64, global_at[usize(r.global_index)], r.addend);
            else if (r.addend >= 0)
                relocate(at, RelPc64, code(ext(m).fns[usize(r.addend - Ftlx::first_fn)]->text_pos), 0);
        }
        for (const Ftlx::Slot& s : ext(m).slots) {
            if (s.global != table) continue;
            if (s.offset != Ftlx::frame_personality) fatal("internal: a frame table in another form");
            const Place word = put(Relro, reinterpret_cast<const u8*>("\0\0\0\0\0\0\0"), 8, 8);
            relocate(word, Rel64, symbol(s.symbol), 0);
            relocate({Frames, p.at + personality_at}, RelPc64, word, 0);
        }
    }
    void data_relocations() {
        for (usize i = 0; i < m.globals.size(); ++i) {
            const Place p = global_at[i];
            if (p.section == None) continue;
            for (const Global::Reloc& r : m.globals[i].relocs) {
                const Place at{p.section, p.at + r.offset};
                if (r.string_index >= 0) relocate(at, Rel64, string(r.string_index), r.addend);
                else if (r.global_index >= 0) relocate(at, Rel64, global_at[usize(r.global_index)], r.addend);
                else if (r.addend >= 0)
                    if (const Function* f = ext(m).fns[usize(r.addend - Ftlx::first_fn)]) function(at, Rel64, f, 0);
            }
        }
        for (const Ftlx::Slot& s : ext(m).slots) {
            const Place p = global_at[usize(s.global)];
            if (p.section == None) continue;
            // (the word with a function's address, which only the function's own stub would read)
            if (s.global >= ext(m).slot0 && !read_by_code.contains(s.global)) continue;
            if (s.kind != Ftlx::Slot::Address && s.kind != Ftlx::Slot::Jump)
                fatal("an object file for other linkers can't have this yet: a word of kind {} in '{}'", int(s.kind),
                    m.globals[usize(s.global)].name);
            relocate({p.section, p.at + s.offset}, Rel64, symbol(s.symbol), s.addend);
        }
        for (i32 g : ext(m).frames)
            if (global_at[usize(g)].section != None) frames(g);
        // (the library's own objects, as std::cout, in all files first)
        auto run = [&](Kind k, const Function* f) {
            relocate(put(k, reinterpret_cast<const u8*>("\0\0\0\0\0\0\0"), 8, 8), Rel64, code(f->text_pos), 0);
        };
        if (run_first) run(InitFirst, run_first);
        if (m.main && Ftlx::dyn.system) run(Init, m.main);
        put(Info, reinterpret_cast<const u8*>(info.data()), info.size(), 1);
    }

    void write(const char* path) {
        static constexpr struct { const char* name; u32 type; u64 flags;
        } kinds[Kinds] = {{"", 0, 0}, {".text", Elf::Progbits, Elf::Alloc | Elf::Exec},
            {".rodata", Elf::Progbits, Elf::Alloc}, {".data.rel.ro", Elf::Progbits, Elf::Alloc | Elf::Write},
            {".data", Elf::Progbits, Elf::Alloc | Elf::Write}, {".bss", Elf::Nobits, Elf::Alloc | Elf::Write},
            {".tdata", Elf::Progbits, Elf::Alloc | Elf::Write | Elf::Tls},
            {".tbss", Elf::Nobits, Elf::Alloc | Elf::Write | Elf::Tls}, {".eh_frame", Elf::Progbits, Elf::Alloc},
            {".init_array", Elf::InitArray, Elf::Alloc | Elf::Write},
            {".init_array.00100", Elf::InitArray, Elf::Alloc | Elf::Write},
            {Ftlx::object_info.data(), Elf::Progbits, Elf::Exclude}};
        String out(64, '\0'), section_names(1, '\0');
        Vec<Elf::Section> heads(1);
        heads.reserve(sections.size() * 2);
        auto add = [&](const void* data, usize n, u64 al) {
            while (out.size() % al) out += '\0';
            out.append(static_cast<const char*>(data), n);
            return out.size() - n;
        };
        auto named = [&](const String& n) {
            section_names += n + '\0';
            return u32(section_names.size() - n.size() - 1);
        };
        u32 kind_names[Kinds] = {}, rela_names[Kinds] = {};
        for (u32 k = 1; k < Kinds; ++k)
            rela_names[k] = named(String(".rela") + kinds[k].name), kind_names[k] = rela_names[k] + 5;
        for (usize k = 1; k < sections.size(); ++k) {
            const Section& s = sections[k];
            const auto& kind = kinds[s.kind];
            const u64 at =
                kind.type == Elf::Nobits ? out.size() : add(s.data ? s.data : s.bytes.data(), s.size, s.align);
            heads.push_back({kind_names[s.kind], kind.type, kind.flags, 0, at, s.size, 0, 0, s.align, 0});
        }
        std::ranges::stable_sort(relocs, {}, [](const SectionReloc& r) {
            return Pair(r.section, r.r.at);
        });  // (a thread-local's address and its call belong together)
        u32 symtab = u32(sections.size());
        for (usize k = 0; k < relocs.size(); ++k) symtab += !k || relocs[k].section != relocs[k - 1].section;
        // Symbols: none, the sections, the local ones, the global ones.
        struct Entry { u32 name; u8 info, other; u16 section; u64 value, size; };
        static_assert(sizeof(Entry) == 24);
        const u32 first = u32(sections.size() + locals.size());
        Vec<Entry> all(1);
        Vec<u32> wide(1);  // (numbers from 0xff00 on stand in a section of their own)
        all.reserve(first + globals.size());
        auto symbol = [&](const Symbol& s) {
            all.push_back({s.name, s.info, s.other, u16(s.section < 0xff00 ? s.section : 0xffff), s.value, s.size});
            if (sections.size() > 0xff00) wide.push_back(s.section < 0xff00 ? 0 : s.section);
        };
        for (u32 k = 1; k < sections.size(); ++k) symbol({0, Elf::SectionSym, 0, k, 0, 0});
        for (const Symbol& s : locals) symbol(s);
        for (const Symbol& s : globals) symbol(s);
        struct Rela { u64 at, info; i64 addend; };
        Vec<Rela> list;
        for (usize k = 0; k < relocs.size();) {
            const u32 s = relocs[k].section;
            for (list.clear(); k < relocs.size() && relocs[k].section == s; ++k) {
                const Elf::Reloc& r = relocs[k].r;
                list.push_back({r.at,
                    u64(r.symbol & global_bit ? (r.symbol & ~global_bit) + first : r.symbol) << 32 | r.type, r.addend});
            }
            heads.push_back({rela_names[sections[s].kind], Elf::Rela, 0x40, 0, add(list.data(), list.size() * 24, 8),
                list.size() * 24, symtab, s, 8, 24});
        }
        heads.push_back({named(".symtab"), Elf::Symtab, 0, 0, add(all.data(), all.size() * 24, 8), all.size() * 24,
            symtab + 1, first, 8, 24});
        heads.push_back({named(".strtab"), 3, 0, 0, add(names.data(), names.size(), 1), names.size(), 0, 0, 1, 0});
        heads.push_back({named(".note.GNU-stack"), Elf::Progbits, 0, 0, out.size(), 0, 0, 0, 1, 0});
        if (wide.size() > 1)
            heads.push_back({named(".symtab_shndx"), Elf::SymtabShndx, 0, 0, add(wide.data(), wide.size() * 4, 4),
                wide.size() * 4, symtab, 0, 4, 4});
        const u32 own = named(".shstrtab"), last = u32(heads.size());
        heads.push_back(
            {own, 3, 0, 0, add(section_names.data(), section_names.size(), 1), section_names.size(), 0, 0, 1, 0});
        if (last >= 0xff00) heads[0].size = last + 1, heads[0].link = last;
        const u64 table = add(heads.data(), heads.size() * 64, 8);
        auto set = [&](usize at, auto v) { std::memcpy(out.data() + at, &v, sizeof v); };
        std::memcpy(out.data(), "\x7f" "ELF\x02\x01\x01", 7);
        set(16, u16(1)), set(18, u16(62)), set(20, u32(1)), set(40, table), set(52, u16(64)), set(58, u16(64)),
            set(60, u16(last < 0xff00 ? last + 1 : 0)), set(62, u16(last < 0xff00 ? last : 0xffff));
        write_output_file(path, {StringView(out)}, false);
    }

    void run(const char* path) {
        lay_out(), name_things(), code_relocations(), data_relocations(), write(path);
    }
};
