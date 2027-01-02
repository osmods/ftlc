// The .obj file on Windows: what ElfObject has collected, as a COFF object that Microsoft's linker and lld-link take.

struct CoffObject : ElfObject {
    enum : u32 { Absolute64 = 1, Relative32 = 4, FromSection = 11, InImage = 3 };  // (IMAGE_REL_AMD64_...)
    enum : u32 { RelPc32 = 2, RelPlt32 = 4 };                          // (ELF's, which code_x64.cpp makes)
    struct Kinds_ {
        const char* name;
        u32 flags;
    };
    static constexpr u32 no_bytes = 0x80, comdat = 0x1000;
    static constexpr Kinds_ kinds[Kinds] = {{}, {".text$mn", 0x60000020}, {".rdata", 0x40000040}, {".rdata", 0x40000040}, {".data", 0xC0000040},
        {".bss", 0xC0000080}, {".tls$", 0xC0000040}, {".tls$", 0xC0000040}, {".pdata", 0x40000040}, {".CRT$XCU", 0x40000040}, {".CRT$XCT", 0x40000040},
        {Ftlx::object_info.data(), 0xA40}};

    // Calls of Windows' own functions go through FTLC's thunks, which load __imp_NAME from the import library. A variable with
    // __declspec(dllimport) is found there too, without a word of our own. The number of the module for its thread-locals is
    // the C library's _tls_index (rt/windows.c reads it at the end of the directory it has in a DLL).
    void outside_things() {
        while (img.a.code.size() % 64) img.a.code.push_back(0xCC);
        const u64 from = img.a.code.size();
        append_host_thunks(img, m);
        if (const u64 end = img.a.code.size(); end != from) {
            pieces.push_back({from, end, u32(sections.size())});
            sections.push_back({Text, end - from, 16});
        }
        global_at.resize(m.globals.size());
        UnorderedMap<i32, Pair<String, i64>> instead;  // of a global: the symbol, and where in the global it would stand
        auto replace = [&](i32 g, String symbol, i64 at) {
            sections[global_at[usize(g)].section].kind = None, global_at[usize(g)] = {};
            instead[g] = {std::move(symbol), at};
        };
        UnorderedSet<i32> words;
        UnorderedSet<String> variables;
        for (const auto& [v, slot] : ext(m).var_slot) words.insert(slot);
        for (const Ftlx::Slot& s : ext(m).slots)
            if (words.contains(s.global) && global_at[usize(s.global)].section != None && Ftlx::dyn.imported.contains(s.symbol))
                replace(s.global, "__imp_" + s.symbol, 0), variables.insert(s.symbol);
        for (const Ftlx::Slot& s : ext(m).slots)
            if (global_at[usize(s.global)].section != None && variables.contains(s.symbol))
                fatal("static data can't hold the address of '{}', which has __declspec(dllimport)", s.symbol);
        for (usize g = 0; g < m.globals.size(); ++g)
            if (m.globals[g].name == "__ftl_x_tls_directory" && global_at[g].section != None) replace(i32(g), "_tls_index", 40);
        UnorderedMap<i32, const ImportLibrary*> tables;
        for (const ImportLibrary& l : img.link.imports) tables[l.table] = &l;
        std::erase_if(img.link.relocs, [&](const Reloc& r) {
            if (r.is_string || r.kind != RelocKind::Rel32) return false;
            if (auto t = tables.find(r.index); t != tables.end())
                return relocate(code(r.at), RelPc32, symbol("__imp_" + t->second->names[usize(r.addend / 8)]), -4), true;
            auto it = instead.find(r.index);
            if (it == instead.end()) return false;
            return relocate(code(r.at), RelPc32, symbol(it->second.first), r.addend - it->second.second - 4), true;
        });
    }

    // The unwind tables: begin, end and description of each part of a function. (None for a function that the linker may leave
    // out for another file's.)
    void unwind() {
        UnorderedSet<u32> shared;
        for (const Symbol& s : globals)
            if (s.section && s.info >> 4 == Elf::Weak) shared.insert(s.section);
        UnorderedMap<String, u64> known;
        each_frame(img.link.funcs, [&](u32 from, u32 to, const Vec<u8>& info) {
            const Place begin = code(from);
            if (shared.contains(begin.section)) return;
            auto [it, fresh] = known.try_emplace(String(info.begin(), info.end()));
            if (fresh) it->second = put(Rodata, info.data(), info.size(), 4).at;
            static constexpr u8 zeros[12] = {};
            const Place entry = put(Frames, zeros, 12, 4);
            relocate(entry, InImage, begin, 0), relocate({Frames, entry.at + 4}, InImage, begin, to - from);
            relocate({Frames, entry.at + 8}, InImage, Place{Rodata, it->second}, 0);
        });
    }

    void write(const char* path) {
        // Of each section its number in the file (0: left out), its symbol's, its bytes and references.
        struct Out { u32 number = 0, symbol = 0, flags = 0; String bytes; Vec<const Elf::Reloc*> relocs; };
        Vec<Out> outs(sections.size());
        u32 count = 0;
        for (usize k = 1; k < sections.size(); ++k) {
            const Section& s = sections[k];
            if (s.kind == None || (k < Kinds && !s.size)) continue;
            Out& o = outs[k];
            o.number = ++count, o.flags = kinds[s.kind].flags | u32(std::countr_zero(min<u64>(s.align, 8192)) + 1) << 20;
            if (s.kind == Tbss) o.bytes.assign(s.size, '\0');
            else if (s.kind != Bss) o.bytes.assign(reinterpret_cast<const char*>(s.data ? s.data : s.bytes.data()), s.size);
        }
        // (a function or variable that other files may have too: the linker keeps one)
        for (const Symbol& s : globals)
            if (s.section && s.info >> 4 == Elf::Weak) outs[s.section].flags |= comdat;
        String options;  // (the linker's options in the file)
        if (Ftlx::dyn.names_c_library)  // (as cl does; the last has the functions that are inline in <stdio.h>)
            options += " /DEFAULTLIB:libcmt.lib /DEFAULTLIB:oldnames.lib /DEFAULTLIB:legacy_stdio_definitions.lib";
        for (const ImportLibrary& l : img.link.imports) {
            const StringView dll = l.dll, name = dll.starts_with("api-ms-win-core-synch") ? "synchronization" : dll.substr(0, dll.rfind('.'));
            if (!l.names.empty()) options += " /DEFAULTLIB:" + String(name) + ".lib";
        }
        if (Ftlx::dyn.hidden_default)
            for (const Symbol& s : globals)
                if (s.section && !s.other)
                    options += String(" /EXPORT:") + (names.c_str() + s.name) + ((s.info & 15) == Elf::Func ? "" : ",DATA");

        String strings(4, '\0'), table;
        u32 symbols = 0;
        auto put = [](String& to, auto v) { to.append(reinterpret_cast<const char*>(&v), sizeof v); };
        auto text = [&](StringView n) {
            const u32 at = u32(strings.size());
            strings += n, strings += '\0';
            return at;
        };
        auto entry = [&](StringView n, u64 value, i32 section, u16 type, u8 kind, u8 more) {
            if (n.size() <= 8) table += n, table.append(8 - n.size(), '\0');
            else put(table, 0u), put(table, text(n));
            put(table, u32(value)), put(table, i16(section)), put(table, type), put(table, kind), put(table, more);
            symbols += 1 + more;
            return symbols - 1 - more;
        };
        enum : u8 { External = 2, Static = 3, WeakExternal = 105 };
        for (const SectionReloc& r : relocs)
            if (outs[r.section].number) outs[r.section].relocs.push_back(&r.r);
        for (usize k = 1; k < sections.size(); ++k) {
            Out& o = outs[k];
            if (!o.number) continue;
            o.symbol = entry(kinds[sections[k].kind].name, 0, i32(o.number), 0, Static, 1);
            put(table, u32(sections[k].size)), put(table, u16(min<usize>(o.relocs.size(), 0xffff))), put(table, u16(0)), put(table, 0u);
            put(table, u16(0)), put(table, u8(o.flags & comdat ? 2 : 0)), table.append(3, '\0');
        }
        Vec<u32> number;
        for (const Symbol& s : globals) {
            const StringView n = names.c_str() + s.name;
            if (!s.section && s.info >> 4 == Elf::Weak) {  // (null if nobody has it)
                const u32 null = entry(".null." + String(n), 0, -1, 0, Static, 0);
                number.push_back(entry(n, 0, 0, 0, WeakExternal, 1));
                put(table, null), put(table, 3u), table.append(10, '\0');
                continue;
            }
            number.push_back(entry(n, s.value, i32(outs[s.section].number), (s.info & 15) == Elf::Func ? 0x20 : 0, External, 0));
        }
        for (const Symbol& s : locals)
            if (outs[s.section].number)
                entry(names.c_str() + s.name, s.value, i32(outs[s.section].number), (s.info & 15) == Elf::Func ? 0x20 : 0, Static, 0);

        if (count + 1 > 0xfeff) fatal("-fobject-code: more functions and variables than a COFF file can have");
        const u32 all = count + !options.empty();
        String heads, body;
        const usize begin = 20 + 40 * usize(all);
        auto head = [&](const char* n, const String& bytes, u64 size, u32 flags, Span<const Elf::Reloc* const> list) {
            const StringView name = n;
            if (name.size() <= 8) heads += name, heads.append(8 - name.size(), '\0');
            else {
                String at = "/" + std::to_string(text(name));
                at.resize(8), heads += at;
            }
            while (body.size() % 4) body += '\0';
            const usize at = body.size();
            body += bytes;
            while (body.size() % 4) body += '\0';
            const bool many = list.size() >= 0xffff;  // (then the first one is their number)
            put(heads, 0u), put(heads, 0u), put(heads, u32(size)), put(heads, bytes.empty() ? 0u : u32(begin + at));
            put(heads, list.empty() ? 0u : u32(begin + body.size())), put(heads, 0u);
            put(heads, u16(many ? 0xffff : list.size())), put(heads, u16(0)), put(heads, flags | (many ? 0x01000000u : 0u));
            if (many) put(body, u32(list.size() + 1)), put(body, 0u), put(body, u16(0));
            for (const Elf::Reloc* r : list) {
                // What is added stands in the place itself. (Relative32 counts from behind its four bytes.)
                const bool wide = r->type == Rel64, near = r->type == RelPc32 || r->type == RelPlt32;
                if (!wide && !near && r->type != FromSection && r->type != InImage) fatal("internal: a reference of kind {} in a COFF file", r->type);
                const i64 v = r->addend + (near ? 4 : 0);
                if (!wide && v != i32(v)) fatal("-fobject-code: a reference {} bytes into something, a COFF file has room for 2 GB", v);
                std::memcpy(body.data() + at + r->at, &v, wide ? 8 : 4);
                put(body, u32(r->at)), put(body, r->symbol & global_bit ? number[r->symbol & ~global_bit] : outs[r->symbol].symbol);
                put(body, u16(wide ? Absolute64 : near ? u32(Relative32) : r->type));
            }
        };
        for (usize k = 1; k < sections.size(); ++k)
            if (const Out& o = outs[k]; o.number) head(kinds[sections[k].kind].name, o.bytes, sections[k].size, o.flags, o.relocs);
        if (!options.empty()) head(".drectve", options, options.size(), 0x100A00, {});

        String out;
        put(out, u16(0x8664)), put(out, u16(all)), put(out, 0u), put(out, u32(begin + body.size())), put(out, symbols), put(out, 0u);
        const u32 size = u32(strings.size());
        std::memcpy(strings.data(), &size, 4);
        out += heads, out += body, out += table, out += strings;
        write_output_file(path, {StringView(out)}, false);
    }

    void run(const char* path) {
        static_assert(Absolute64 == Rel64);
        img.link.debug = true;  // (Image::append then notes the frames)
        lay_out(), name_things(), outside_things(), code_relocations(), unwind();
        for (const Piece& p : pieces) sections[p.section].data = img.a.code.data() + p.from;
        data_relocations([](i32) {}), write(path);
    }
};
