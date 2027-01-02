// The .o file on macOS: what ElfObject has collected, as a Mach-O object that Apple's linker takes.
// A file has 255 sections at most there, so things of one kind share one. Each keeps a symbol where it begins: the linker
// divides the sections at the symbols and can leave out each part by itself.

struct MachObject : ElfObject {
    enum : u32 { Pointer = Rel64, Branch = 2, Page = 3, PageOffset = 4, ToGot = 7, ThreadPage = 8, ThreadOffset = 9, Addend = 10,
        Distance = 100, Distance4 };  // (the last two: from the beginning of the thing it stands in, 8 and 4 bytes)
    enum : u8 { Variables = Kinds, Exceptions, MachKinds };
    struct Kinds_ {
        const char *segment, *name;
        u32 flags;
    };
    static constexpr u32 zero_fill = 1, zero_fill_tls = 0x12;
    static constexpr Kinds_ kinds[MachKinds] = {{}, {"__TEXT", "__text", 0x80000400}, {"__TEXT", "__const", 0},
        {"__DATA", "__const", 0}, {"__DATA", "__data", 0}, {"__DATA", "__bss", zero_fill}, {"__DATA", "__thread_data", 0x11},
        {"__DATA", "__thread_bss", zero_fill_tls}, {"__TEXT", "__eh_frame", 0x6800000b}, {"__DATA", "__mod_init_func", 9},
        {"__DATA", "__mod_init_func", 9}, {"__DWARF", "__ftlc_object", 0x02000000}, {"__DATA", "__thread_vars", 0x13},
        {"__TEXT", "__gcc_except_tab", 0}};

    Place add(u8 kind, Vec<u8> bytes, u64 align) {
        Section& s = sections.emplace_back(Section{Kind(kind), bytes.size(), align});
        s.bytes = std::move(bytes);
        return {u32(sections.size() - 1)};
    }

    // A thread-local's name means its descriptor: {the function that finds it, a word for the loader, its first value}.
    UnorderedMap<u32, u32> descriptor;  // of the section with the first value
    void thread_locals() {
        for (usize i = 0; i < m.globals.size(); ++i) {
            const Place first = global_at[i];
            if (!m.globals[i].tls || first.section == None) continue;
            const Place d = add(Variables, Vec<u8>(24), 8);
            relocate(d, Pointer, symbol("_tlv_bootstrap"), 0);
            relocate({d.section, 16}, Pointer, first, 0);
            descriptor[first.section] = d.section;
        }
        for (Symbol& s : globals)
            if (auto it = descriptor.find(s.section); it != descriptor.end()) s.section = it->second;
    }
    // The linker may take another file's function for a weak name. One that has more names, or that this file's own code
    // has to reach (ElfObject::name_things), keeps its place for itself: the weak name is a jump to it.
    void other_names() {
        UnorderedMap<u32, u32> count;
        for (const Symbol& s : globals) ++count[s.section];
        for (const String& n : ext(m).two_in_one)
            if (auto it = global_symbol.find(n); it != global_symbol.end()) ++count[globals[it->second].section];
        for (Symbol& s : globals) {
            if (!s.section || sections[s.section].kind != Text || count[s.section] == 1 || s.info >> 4 != Elf::Weak) continue;
            const Place jump = add(Text, {0, 0, 0, 0x14}, 4);
            relocate(jump, Branch, Place{s.section}, 0);
            define_in(s, jump, 4);
        }
    }

    void code_relocations() {
        for (const Reloc& r : img.link.relocs) {
            const Place at = code(r.at);
            if (r.kind == RelocKind::A64Call26) {
                function(at, Branch, r.func, 0);
                continue;
            }
            if (r.kind != RelocKind::A64AdrPage21 && r.kind != RelocKind::A64Lo12) no_relocation(r);
            const bool page = r.kind == RelocKind::A64AdrPage21;
            if (!r.is_string && tls_slots.contains(r.index)) {  // (tls_call: the ABI's sequence)
                const Ftlx::Slot& s = ext(m).slots[usize(tls_slots.find(r.index)->second)];
                const u32 type = page ? ThreadPage : ThreadOffset;
                if (s.own < 0) relocate(at, type, symbol(s.symbol), 0);
                else relocate(at, type, Place{descriptor[global_at[usize(s.own)].section]}, 0);
                continue;
            }
            if (!r.is_string) read_by_code.insert(r.index);
            relocate(at, page ? Page : PageOffset, r.is_string ? string(r.index) : global_at[usize(r.index)], r.addend);
        }
    }

    // The frame table and what it refers to, as ElfObject::frames, in the form that Apple's assembler has: everything is a
    // distance, and the linker makes its own tables from it. It loses a distance between the exception table's symbol and
    // its first byte, so that table is written anew too.
    void frames(i32 table) {
        static constexpr u8 rules[] = {0x0c, 29, 32, 0x9d, 4, 0x9e, 3, 0x93, 2};
        static_assert(std::ranges::equal(rules, std::span(frame_rules).subspan(2, sizeof rules)));
        const Global& g = m.globals[usize(table)];
        String personality;
        for (const Ftlx::Slot& s : ext(m).slots)
            if (s.global == table) personality = s.symbol;
        Vec<u8>& b = sections[Frames].bytes;
        auto bytes = [&](std::initializer_list<u8> v) { b.insert(b.end(), v); };
        auto number = [&](u64 v, usize n) {
            for (usize k = 0; k < n; ++k) b.push_back(u8(v >> 8 * k));
        };
        auto head = [&](bool lsda) {
            const usize at = b.size();
            number(lsda ? 32 : 24, 4), number(0, 4);
            if (lsda) bytes({1, 'z', 'P', 'L', 'R', 0, 1, 0x78, 30, 7, 0x9b});
            else bytes({1, 'z', 'R', 0, 1, 0x78, 30, 1, 0x10});
            if (lsda) relocate({Frames, b.size()}, ToGot, symbol(personality), 0), number(0, 4), bytes({0x10, 0x10});
            b.insert(b.end(), std::begin(rules), std::end(rules));
            b.resize(at + (lsda ? 36 : 28));
            return at;
        };
        struct Frame { const Function* f = nullptr; i32 lsda = -1; };
        constexpr usize entry = 48;  // bytes of each in the table, and of its head
        Vec<Frame> list(g.data.size() / entry - 1);
        for (const Global::Reloc& r : g.relocs) {
            if (r.offset < entry) continue;
            Frame& f = list[r.offset / entry - 1];
            if (r.global_index >= 0) f.lsda = r.global_index;
            else f.f = ext(m).fns[usize(r.addend - Ftlx::first_fn)];
        }
        Optional<usize> heads[2];
        for (usize k = 0; k < list.size(); ++k) {
            const auto [f, lsda] = list[k];
            if (!f) continue;
            const bool with = lsda >= 0;
            if (!heads[with]) heads[with] = head(with);
            number(with ? 32 : 24, 4), number(b.size() - *heads[with], 4);
            relocate({Frames, b.size()}, Distance, code(f->text_pos), 0), number(0, 8);
            u64 size;
            std::memcpy(&size, g.data.data() + (k + 1) * entry + 16, 8);
            number(size, 8), b.push_back(with ? 8 : 0);
            if (with) relocate({Frames, b.size()}, Distance, exception_table(lsda), 0), number(0, 8);
            b.resize((b.size() + 3) / 4 * 4);
        }
        sections[Frames].size = b.size(), sections[Frames].align = 8;
    }
    // (PluginParser::gnu_lsda: the landing, 4 bytes behind the beginning of a function, for the whole of each; catch (...))
    UnorderedMap<i32, Place> tables;
    Place exception_table(i32 g) {
        auto [it, fresh] = tables.try_emplace(g);
        if (!fresh) return it->second;
        const Place p = it->second =
            add(Exceptions, {0x1b, 0, 0, 0, 0, 0x1b, 15, 1, 7, 0, 0xff, 0xff, 0xff, 0x7f, 4, 1, 1, 0, 0, 0, 0, 0}, 4);
        for (const Global::Reloc& r : m.globals[usize(g)].relocs)
            relocate({p.section, 1}, Distance4, code(ext(m).fns[usize(r.addend - Ftlx::first_fn)]->text_pos), 0);
        return p;
    }

    void write(const char* path) {
        static constexpr u8 order[] = {Text, Rodata, Exceptions, Frames, Relro, Data, InitFirst, Init, Variables, Tdata, Info, Tbss, Bss};
        struct Head {
            char name[16] = {}, segment[16] = {};
            u64 addr = 0, size = 0;
            u32 offset = 0, align = 0, relocs_at = 0, relocs = 0, flags = 0, more[3] = {};
        };
        struct Entry { u32 name; u8 type, section; u16 desc; u64 value; };
        struct Relocation { u32 at, what; };
        static_assert(sizeof(Head) == 80 && sizeof(Entry) == 16);
        auto zero = [](const Head& h) { return h.flags == zero_fill || h.flags == zero_fill_tls; };
        // Where everything is. (Nothing may be empty: two symbols in one place would be one thing.)
        Vec<Head> heads;
        Vec<Pair<u8, u64>> place(sections.size());  // section, from 1, and address
        String body;
        u64 end = 0;
        for (u8 kind : order) {
            u64 most = 1;
            for (usize k = 1; k < sections.size(); ++k)
                if (sections[k].kind == kind) most = max(most, sections[k].align);
            for (usize k = 1; k < sections.size(); ++k) {
                const Section& s = sections[k];
                if (s.kind != kind || (k < Kinds && !s.size)) continue;
                const auto& how = kinds[kind];
                if (heads.empty() || StringView(how.name) != StringView(heads.back().name, strnlen(heads.back().name, 16))
                    || StringView(how.segment) != StringView(heads.back().segment, strnlen(heads.back().segment, 16))) {
                    Head& h = heads.emplace_back();
                    std::memcpy(h.name, how.name, std::strlen(how.name));
                    std::memcpy(h.segment, how.segment, std::strlen(how.segment));
                    h.flags = how.flags, h.addr = end = (end + most - 1) / most * most;
                }
                Head& h = heads.back();
                h.align = max(h.align, u32(std::countr_zero(s.align)));
                end = (end + s.align - 1) / s.align * s.align;
                place[k] = {u8(heads.size()), end};
                if (!zero(h)) {
                    body.resize(end);
                    body.append(reinterpret_cast<const char*>(s.data ? s.data : s.bytes.data()), s.size);
                }
                end += max<u64>(s.size, 1);
                h.size = end - h.addr;
                if (!zero(h)) body.resize(end);
            }
        }
        for (Head& h : heads) end = max(end, h.addr + h.size);

        // Symbols: the local ones, those the file defines, those it needs.
        String strings(1, '\0');
        Vec<Entry> all;
        auto text = [&](const String& n) {
            const u32 at = u32(strings.size());
            strings += n, strings += '\0';
            return at;
        };
        auto named = [&](u32 n) { return StringView(names.c_str() + n); };
        Vec<u32> at_begin(sections.size(), 0), number(globals.size(), 0);  // (of a symbol, + 1)
        Vec<u32> function_name(sections.size(), 0);
        Vec<u8> has_name(sections.size(), 0);
        for (const Symbol& s : globals)
            if (s.section && !s.value) has_name[s.section] = 1;
        for (const Symbol& s : locals)
            if (s.section && !s.value && !function_name[s.section]) function_name[s.section] = s.name;
        for (u32 k = 1; k < sections.size(); ++k) {
            if (has_name[k] || !place[k].first) continue;
            const u32 n = function_name[k];
            all.push_back({text(n ? "_" + String(named(n)) : "l_" + std::to_string(k)), 0xe, place[k].first, 0, place[k].second});
            at_begin[k] = u32(all.size());
        }
        const u32 local = u32(all.size());
        enum : u8 { External = 1, Private = 0x10 };
        enum : u16 { WeakReference = 0x40, WeakDefinition = 0x80 };
        for (const bool defined : {true, false})
            for (usize k = 0; k < globals.size(); ++k) {
                const Symbol& s = globals[k];
                if (!!s.section != defined) continue;
                const bool weak = s.info >> 4 == Elf::Weak;
                all.push_back({text("_" + String(named(s.name))), u8((defined ? 0xe : 0) | External | (s.other ? Private : 0)),
                    defined ? place[s.section].first : u8(0), u16(!weak ? 0 : defined ? WeakDefinition : WeakReference),
                    defined ? place[s.section].second + s.value : 0});
                number[k] = u32(all.size());
                if (defined && !s.value && !at_begin[s.section]) at_begin[s.section] = u32(all.size());
            }
        const u32 defined = u32(std::ranges::count_if(globals, [](const Symbol& s) { return s.section != None; }));
        if (all.size() >> 24) fatal("-fobject-code: more symbols than a Mach-O file can have");

        // References: a pair for a distance, and before one into the middle of something how far.
        Vec<Vec<Pair<u32, Vec<Relocation>>>> lists(heads.size());
        for (const SectionReloc& r : relocs) {
            const auto [section, begin] = place[r.section];
            const Head& h = heads[usize(section - 1)];
            const u32 at = u32(begin + r.r.at - h.addr);
            const u32 symbol = (r.r.symbol & global_bit ? number[r.r.symbol & ~global_bit] : at_begin[r.r.symbol]) - 1;
            auto entry = [&](u32 type, u32 what, bool relative, u32 length, bool is_symbol = true) {
                return Relocation{at, what | u32(relative) << 24 | length << 25 | u32(is_symbol) << 27 | type << 28};
            };
            auto store = [&](u64 v, usize n) { std::memcpy(body.data() + begin + r.r.at, &v, n); };
            Vec<Relocation> list;
            const i64 addend = r.r.addend;
            switch (r.r.type) {
                case Pointer: store(u64(addend), 8), list = {entry(0, symbol, false, 3)}; break;
                case Distance:
                case Distance4: {
                    const u32 length = r.r.type == Distance ? 3 : 2;
                    store(u64(addend) - r.r.at, 1u << length);
                    list = {entry(1, at_begin[r.section] - 1, false, length), entry(0, symbol, false, length)};
                    break;
                }
                case ToGot: list = {entry(ToGot, symbol, true, 2)}; break;
                default:
                    if (addend < -(1 << 23) || addend >= 1 << 23)
                        fatal("-fobject-code: a reference {} bytes into something, a Mach-O file has room for 8 MB", addend);
                    if (addend) list.push_back(entry(Addend, u32(addend) & 0xffffff, false, 2, false));
                    list.push_back(entry(r.r.type, symbol, r.r.type != PageOffset && r.r.type != ThreadOffset, 2));
            }
            lists[usize(section - 1)].push_back({at, std::move(list)});
        }

        const u32 commands = 72 + 80 * u32(heads.size()) + 24 + 24 + 80, begin = (32 + commands + 63) / 64 * 64;
        String tail;
        const usize relocs_at = begin + (body.size() + 7) / 8 * 8;
        for (usize k = 0; k < heads.size(); ++k) {
            Head& h = heads[k];
            if (!zero(h)) h.offset = u32(begin + h.addr);
            h.relocs_at = lists[k].empty() ? 0 : u32(relocs_at + tail.size());
            std::ranges::stable_sort(lists[k], std::greater<>(), &Pair<u32, Vec<Relocation>>::first);
            for (const auto& [at, list] : lists[k])
                h.relocs += u32(list.size()), tail.append(reinterpret_cast<const char*>(list.data()), list.size() * 8);
        }
        const u32 symbols_at = u32(relocs_at + tail.size()), strings_at = symbols_at + u32(all.size() * 16);
        String out;
        auto words = [&](std::initializer_list<u32> v) { out.append(reinterpret_cast<const char*>(v.begin()), v.size() * 4); };
        auto longs = [&](std::initializer_list<u64> v) { out.append(reinterpret_cast<const char*>(v.begin()), v.size() * 8); };
        words({0xfeedfacf, 0x0100000c, 0, 1, 4, commands, 0x2000, 0});  // (divided at the symbols)
        words({0x19, 72 + 80 * u32(heads.size())}), out.append(16, '\0');
        longs({0, end, begin, body.size()}), words({7, 7, u32(heads.size()), 0});
        out.append(reinterpret_cast<const char*>(heads.data()), heads.size() * 80);
        words({0x32, 24, Ftlx::dyn.platform, Ftlx::dyn.oldest, Ftlx::dyn.sdk, 0});
        words({2, 24, symbols_at, u32(all.size()), strings_at, u32(strings.size())});
        words({0xb, 80, 0, local, local, defined, local + defined, u32(all.size()) - local - defined}), out.append(48, '\0');
        out.resize(begin), out += body;
        out.resize(relocs_at), out += tail;
        out.append(reinterpret_cast<const char*>(all.data()), all.size() * 16), out += strings;
        write_output_file(path, {StringView(out)}, false);
    }

    // The functions of libSystem that ftlc's own code calls.
    void host_functions() {
        for (const Function* f : funcs) {
            if (f->code) continue;
            const auto it = m.host_imports.find(f);
            String n = it != m.host_imports.end() ? it->second.second : String(f->name.substr(StringView("__darwin_").size()));
            outside.emplace(f, n == "realpath" ? n + "$DARWIN_EXTSN" : n);
        }
    }

    void run(const char* path) {
        host_functions(), lay_out(), name_things(), other_names(), thread_locals(), code_relocations();
        for (const Piece& p : pieces) sections[p.section].data = img.a.code.data() + p.from;
        data_relocations([&](i32 table) { frames(table); }), write(path);
    }
};
