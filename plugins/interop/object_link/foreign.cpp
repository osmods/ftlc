// Links the object files of other compilers.
// Their data sections become globals of the program and their code stands behind the program's, so that the ELF writer
// lays all of it out as it does the rest. Words of 8 bytes are the relocations and slots it knows; what else has to be
// filled in is a ForeignFix.
namespace Ftl::Backend {
namespace {

#if defined(FTL_ARCH_A64)
constexpr u32 piece_begin[] = {0xA9BF7BFD, 0x910003FD},  // stp x29, x30, [sp, -16]!; mov x29, sp
    piece_nop[] = {0xD503201F}, piece_end[] = {0xA8C17BFD, 0xD65F03C0};  // ldp x29, x30, [sp], 16; ret
#else
constexpr u8 piece_begin[] = {0x48, 0x83, 0xEC, 0x08},  // sub $8,%rsp
    piece_nop[] = {0x90}, piece_end[] = {0x48, 0x83, 0xC4, 0x08, 0xC3};  // add $8,%rsp; ret
#endif

struct ForeignLink {
    using Elf = Ftlx::Elf;
    using Target = Ftlx::ForeignTarget;
    using Fix = Ftlx::ForeignFix;
    struct Definition {
        Target to;
        const String* from = nullptr;
        bool weak = false;
        bool hidden = false;
    };
    struct Place {
        Target to;  // Null: the section is left out
        bool twice = false;  // another file's copy is used
        bool reached = false;
    };
    struct Input {
        const Ftlx::ForeignObject* object;
        std::unique_ptr<Elf> elf;
        Vec<Place> places;
        bool used = false;
    };
    IR::Module& m;
    Vec<Input> inputs;
    Vec<u8> text;  // of all of them; stands behind the program's
    u32 text_align = 16;
    i32 own_pair = -1;
    UnorderedMap<StringView, Definition> names;
    UnorderedMap<u64, usize> fn_at;  // place in the text -> its number in ext(m).fns
    // The words that code reads an address from: one for each name, or place of a thing without one. (Code names such a
    // word in two halves, its page and the place there, so both must mean the same one.)
    using Word = std::tuple<StringView, u8, i64, u64>;
    static Word word_of(const auto& n, const Target& t) {
        return n.key.empty() ? Word({}, u8(t.kind), t.index, t.at) : Word(n.key, 0, 0, 0);
    }
    OrderedMap<Word, i32> got, got_offset, got_pair;
    UnorderedMap<StringView, u64> stubs;
    UnorderedMap<StringView, Vec<const Input*>> missing;
    UnorderedSet<StringView> groups;
#if defined(FTL_ARCH_A64)
    OrderedMap<Word, i32> descriptors;
    OrderedMap<Word, u32> small_at;
    i32 small = -1;
    // gcc's -fpic and -fpie (not -fPIC, -fPIE) want all such words in one table.
    i32 small_got() {
        if (small < 0) small = words(".got.small", 1);
        return small;
    }
    u32 small_got_of(const auto& n, const Target& t) {
        auto [it, fresh] = small_at.try_emplace(word_of(n, t), 0);
        if (!fresh) return it->second;
        Global& g = m.globals[small_got()];
        const u32 at = g.size;  // (the first word stays empty)
        g.size += 8, g.data.resize(g.size, 0);
        if (n.out) outside(small, at, n.key, 0, Ftlx::Slot::Address);
        else address(small, at, t, 0);
        return it->second = at;
    }
    // {a function, its argument}: filled in by the loader
    i32 descriptor(const auto& n, const Target& t) {
        auto [it, fresh] = descriptors.try_emplace(word_of(n, t), -1);
        if (!fresh) return it->second;
        const i32 g = it->second = words(".got.tls", 2);
        Ftlx::Slot s;
        s.symbol = n.out ? String(n.key) : String(), s.global = g, s.offset = 0, s.kind = s.TlsDescriptor;
        s.own = n.out ? -1 : t.index, s.addend = n.out ? 0 : i64(t.at);
        ext(m).slots.push_back(std::move(s));
        return g;
    }
#endif

    explicit ForeignLink(IR::Module& module) : m(module) {}

    i32 global(const char* name, u32 size, u32 align) {
        Global& g = m.globals.emplace_back();
        g.name = name, g.size = size, g.align = max(align, 1u);
        ext(m).foreign.keep.push_back(i32(m.globals.size()) - 1);
        return i32(m.globals.size()) - 1;
    }
    i32 words(const char* name, u32 count) {
        const i32 g = global(name, count * 8, 8);
        m.globals[g].zero = false, m.globals[g].data.resize(usize{count} * 8, 0);
        return g;
    }
    usize fn(u64 at) {
        auto [it, fresh] = fn_at.try_emplace(at, ext(m).fns.size());
        if (fresh) {
            Function* f = arena().make<Function>();
            ext(m).fns.push_back(f), ext(m).foreign.fns.push_back({f, at});
        }
        return it->second;
    }
    static const Ftlx::Library* library(StringView name) {
        const String n(name);
        for (const Ftlx::Library& l : Ftlx::dyn.libs)
            if (!l.object && l.defines.contains(n)) return &l;
        return nullptr;
    }

    void fill_up(u64 align) {
        while (text.size() % align) text.push_back(Ftlx::arm64 ? 0 : 0xCC);
    }
    void write(const auto& code) {
        const u8* const bytes = reinterpret_cast<const u8*>(&code);
        text.insert(text.end(), bytes, bytes + sizeof code);
    }

    // Which files.
    void add(const Ftlx::ForeignObject& o) { inputs.push_back({&o, std::make_unique<Elf>(o), {}, false}); }
    static bool defines(const Elf::Symbol& s) { return s.bind != Elf::Local && s.section != Elf::Undefined; }
    void select() {
        UnorderedSet<StringView> have, wanted;
        Vec<StringView> open;
        auto want = [&](StringView n) {
            if (wanted.insert(n).second) open.push_back(n);
        };
        for (const auto& [name, k] : ext(m).exports) have.insert(name);
        for (const auto& [name, g] : ext(m).var_exports) have.insert(name);
        for (const Ftlx::Slot& s : ext(m).slots)
            if (!s.symbol.empty() && !s.optional) want(s.symbol);
        UnorderedMap<StringView, usize> member;
        auto take = [&](Input& in) {
            in.used = true;
            for (const Elf::Symbol& s : in.elf->symbols)
                if (defines(s)) have.insert(s.name);
            for (const Elf::Symbol& s : in.elf->symbols)
                if (s.section == Elf::Undefined && s.bind == Elf::Global) want(s.name);
        };
        auto index = [&](usize from) {
            for (usize k = from; k < inputs.size(); ++k)
                for (const Elf::Symbol& s : inputs[k].elf->symbols)
                    if (inputs[k].object->member && defines(s)) member.try_emplace(s.name, k);
        };
        index(0);
        for (Input& in : inputs)
            if (!in.object->member) take(in);
        auto pull = [&](bool last) {
            for (usize k = 0; k < open.size(); ++k) {
                if (have.contains(open[k]) || (last && library(open[k]))) continue;
                if (auto it = member.find(open[k]); it != member.end() && !inputs[it->second].used)
                    take(inputs[it->second]);
            }
        };
        pull(false);
        // gcc adds these to every link: what of glibc is not in libc.so, and what gcc's code calls.
        for (const String& path : Ftlx::dyn.objects_of_others_last) {
            if (std::ranges::all_of(open, [&](StringView n) { return have.contains(n) || library(n); })) break;
            const usize from = inputs.size();
            static std::list<Vec<Ftlx::ForeignObject>> last;
            for (const Ftlx::ForeignObject& o : (Ftlx::read_foreign(path, last.emplace_back()), last.back())) add(o);
            index(from);
            pull(true);
        }
        erase_if(inputs, [](const Input& in) { return !in.used; });
    }

    // Of a group that several files have, the first stays.
    void choose_groups(Input& in) {
        const Elf& e = *in.elf;
        in.places.resize(e.sections.size());
        // (of ftlc's files the link's main calls the start functions: object_link/link.cpp)
        for (usize k = 0; k < e.sections.size(); ++k)
            if (in.object->number >= 0 && e.sections[k].type == Elf::InitArray) in.places[k].twice = true;
        for (const Elf::Section& s : e.sections) {
            if (s.type != Elf::Group) continue;
            const StringView list = e.bytes(s);
            if (list.size() < 4 || s.info >= e.symbols.size()) e.bad("damaged section group");
            if (!(get_le<u32>(list, 0) & 1) || groups.insert(e.symbols[s.info].name).second) continue;
            for (usize at = 4; at + 4 <= list.size(); at += 4) {
                const u32 k = get_le<u32>(list, at);
                if (k >= e.sections.size()) e.bad("damaged section group");
                in.places[k].twice = true;
            }
        }
    }
    // What the program needs of them, by sections: all others are left out (ftlc's files have one for each function and
    // variable, gcc's with -ffunction-sections and -fdata-sections).
    void reach() {
        struct At {
            Input* in;
            u32 section;
            bool weak;
        };
        UnorderedMap<StringView, At> where;
        UnorderedMap<const Input*, Vec<Vec<u32>>> relocs;  // for each section
        Vec<At> open;
        auto visit = [&](Input& in, u32 k) {
            if (k >= in.places.size() || in.places[k].twice || in.places[k].reached) return;
            in.places[k].reached = true;
            open.push_back({&in, k, false});
        };
        auto visit_name = [&](StringView n) {
            if (auto it = where.find(n); it != where.end()) visit(*it->second.in, it->second.section);
        };
        auto follow = [&](Input& in, u32 k, bool code) {
            const Elf& e = *in.elf;
            for (u32 r : relocs[&in][k]) {
                const StringView list = e.bytes(e.sections[r]);
                for (usize at = 0; at + 24 <= list.size(); at += 24) {
                    const u32 n = get_le<u32>(list, at + 12);
                    if (n >= e.symbols.size()) continue;  // (relocate() says so)
                    const Elf::Symbol& s = e.symbols[n];
                    if (s.bind != Elf::Local) visit_name(s.name);
                    else if (s.section < e.sections.size() && (code || !(e.sections[s.section].flags & Elf::Exec)))
                        visit(in, s.section);
                }
            }
        };
        for (Input& in : inputs) {
            const Elf& e = *in.elf;
            Vec<Vec<u32>>& of = relocs[&in];
            of.resize(e.sections.size());
            for (u32 k = 0; k < e.sections.size(); ++k)
                if (e.sections[k].type == Elf::Rela && e.sections[k].info < of.size())
                    of[e.sections[k].info].push_back(k);
            for (const Elf::Symbol& s : e.symbols) {
                if (!defines(s) || s.section >= in.places.size() || in.places[s.section].twice) continue;
                auto [it, fresh] = where.try_emplace(s.name, At{&in, s.section, s.bind == Elf::Weak});
                if (!fresh && it->second.weak && s.bind != Elf::Weak) it->second = {&in, s.section, false};
            }
        }
        for (const Ftlx::Slot& s : ext(m).slots) visit_name(s.symbol);
        for (const Ftlx::Library& l : Ftlx::dyn.libs)
            if (!l.object)
                for (const String& n : l.needs) visit_name(n);
        for (const auto& [n, at] : where)
            if (library(n)) visit(*at.in, at.section);
        const bool all = Ftlx::dyn.shared || Ftlx::dyn.export_all;
        for (Input& in : inputs)
            for (u32 k = 0; k < in.places.size(); ++k) {
                const Elf::Section& s = in.elf->sections[k];
                const StringView name = in.elf->name(s);
                // (.eh_frame names every function, and doesn't need one)
                if (name == ".eh_frame") in.places[k].reached = true, follow(in, k, false);
                else if (all || (s.flags & Elf::Retain) || (s.type >= Elf::InitArray && s.type <= Elf::PreinitArray)
                    || !name.starts_with(".") || name == ".init" || name == ".fini")
                    visit(in, k);
            }
        while (!open.empty()) {
            const At x = take_back(open);
            follow(*x.in, x.section, true);
        }
    }

    // Where their sections stand.
    void place(Input& in) {
        const Elf& e = *in.elf;
        for (usize k = 0; k < e.sections.size(); ++k) {
            const Elf::Section& s = e.sections[k];
            if (!(s.flags & Elf::Alloc) || s.type == Elf::Note || in.places[k].twice || !in.places[k].reached) continue;
            const StringView name = e.name(s);
            if (name == ".eh_frame" && !Ftlx::dyn.system) continue;  // (nobody reads it)
            if (name == ".init" || name == ".fini") continue;  // (pieces)
            if (Ftlx::apple && name == Ftlx::MachObjectReader::frame) {
                Vec<u8>& all = ext(m).foreign.frames;
                in.places[k].to = {Target::Frames, 0, all.size()};
                all.insert(all.end(), e.bytes(s).begin(), e.bytes(s).end());
                continue;
            }
            if (s.type == Elf::PreinitArray && s.size) e.bad("section " + String(name) + ": not supported");
            if (s.size > 0x7fffffff || s.align > 4096)
                e.bad("section " + String(name) + ": too large, or aligned to more than 4096 bytes");
            const u32 align = max(u32(s.align), 1u);
            const StringView bytes = e.bytes(s);
            if (s.flags & Elf::Exec) {
                if (s.flags & Elf::Write) e.bad("section " + String(name) + ": code that can be written");
                fill_up(align);
                text_align = max(text_align, align);
                in.places[k].to = {Target::Text, 0, text.size()};
                text.insert(text.end(), bytes.begin(), bytes.end());
                continue;
            }
            const i32 g = global(".foreign", u32(s.size), align);
            Global& to = m.globals[g];
            to.zero = s.type == Elf::Nobits, to.tls = s.flags & Elf::Tls,
            to.readonly = !(s.flags & (Elf::Write | Elf::Tls));
            to.data.assign(bytes.begin(), bytes.end());
            in.places[k].to = {Target::Data, g, 0};
            if (name == ".eh_frame") ext(m).frames.push_back(g);
            if (Ftlx::apple && name == Ftlx::MachObjectReader::functions) ext(m).foreign.sections[g] = Ftlx::StartFunctions;
            if (Ftlx::apple && name == Ftlx::MachObjectReader::variables) ext(m).foreign.sections[g] = Ftlx::ThreadVars;
        }
    }
    // Sections .init and .fini: pieces of one function over all files.
    i32 pieces[2] = {-1, -1};
    void join_pieces() {
        for (const bool init : {true, false}) {
            bool any = false;
            u64 start = 0;
            for (Input& in : inputs)
                for (usize k = 0; k < in.elf->sections.size(); ++k) {
                    const Elf::Section& s = in.elf->sections[k];
                    if (!s.size || in.elf->name(s) != (init ? ".init" : ".fini")) continue;
                    if (!any) {
                        fill_up(16);
                        any = true, start = text.size();
                        write(piece_begin);
                    }
                    while (text.size() % max<u64>(s.align, 1)) write(piece_nop);
                    in.places[k].to = {Target::Text, 0, text.size()};
                    const StringView bytes = in.elf->bytes(s);
                    text.insert(text.end(), bytes.begin(), bytes.end());
                }
            if (!any) continue;
            write(piece_end);
            address(pieces[init] = words(init ? ".init" : ".fini", 1), 0, {Target::Text, 0, start}, 0);
        }
    }
    Target in_section(const Input& in, u32 section, u64 at) const {
        if (section == Elf::Absolute) return {Target::Absolute, 0, at};
        Target t = in.places[section].to;
        t.at += at;
        return t;
    }

    // Names.
    void define(StringView name, Definition d) {
        auto [it, fresh] = names.try_emplace(name, d);
        if (fresh) return;
        Definition& was = it->second;
        if (!was.weak && !d.weak) {
            std::fprintf(stderr, "ftlc: error: '%s' is defined in both %s and %s\n", String(name).c_str(),
                was.from->c_str(), d.from->c_str());
            failed = true;
        }
        if (was.weak && !d.weak) was = d;
    }
    bool failed = false;
    void define_all() {
        static const String program = "the program";
        for (const auto& [name, k] : ext(m).exports)
            define(name, {{Target::Fn, i32(k), 0}, &program, ext(m).weak.contains(name)});
        for (const auto& [name, g] : ext(m).var_exports) {  // (macOS: a thread-local's name means its descriptor)
            auto d = m.globals[g].tls ? ext(m).descriptors.find(g) : ext(m).descriptors.end();
            define(name, {{Target::Data, d == ext(m).descriptors.end() ? g : d->second, 0}, &program, ext(m).weak.contains(name)});
        }
        struct Size {
            u64 size, align;
        };
        UnorderedMap<StringView, Size> common;  // int x; in C without -fno-common
        Vec<StringView> order;
        for (const Input& in : inputs)
            for (const Elf::Symbol& s : in.elf->symbols) {
                if (!defines(s)) continue;
                if (s.type == Elf::Ifunc)
                    in.elf->bad("'" + String(s.name) + "' is chosen when the program starts (ifunc): not supported");
                if (s.section == Elf::Common) {
                    auto [it, fresh] = common.try_emplace(s.name, Size{s.size, s.value});
                    if (fresh) order.push_back(s.name);
                    it->second = {max(it->second.size, s.size), max(it->second.align, s.value)};
                } else if (s.section == Elf::Absolute || !in.places[s.section].twice) {
                    define(s.name,
                        {in_section(in, s.section, s.value), &in.object->path, s.bind == Elf::Weak, s.hidden != 0});
                }
            }
        for (StringView n : order)
            if (!names.contains(n))
                names[n] = {
                    {Target::Data, global(".common", u32(common[n].size), u32(common[n].align)), 0}, &program, false};
        if (!names.contains("__dso_handle"))
            names["__dso_handle"] = {{Target::Data, global("__dso_handle", 8, 8), 0}, &program, false, true};
        // The first and last byte of the sections whose names are C identifiers.
        for (Input& in : inputs)
            for (const Elf::Symbol& s : in.elf->symbols)
                if (s.section == Elf::Undefined && !names.contains(s.name)
                    && (s.name.starts_with("__start_") || s.name.starts_with("__stop_")))
                    if (const StringView of = s.name.substr(s.name.starts_with("__start_") ? 8 : 7);
                        any_of(inputs, [&](const Input& x) {
                            return any_of(x.elf->sections, [&](const Elf::Section& y) { return x.elf->name(y) == of; });
                        }))
                        in.elf->bad("it asks for the bounds of section " + String(of) + " (" + String(s.name)
                            + "): not supported");
    }

    // Words with addresses.
    void address(i32 g, u32 at, Target t, i64 addend) {
        Global& to = m.globals[g];
        if (t.kind == Target::Text) to.relocs.push_back({at, -1, -1, Ftlx::first_fn + i64(fn(t.at + u64(addend)))});
        else if (t.kind == Target::Fn && !addend) to.relocs.push_back({at, -1, -1, Ftlx::first_fn + t.index});
        else if (t.kind == Target::Data) to.relocs.push_back({at, -1, t.index, i64(t.at) + addend});
        else if (t.kind == Target::Fn) fatal("an address inside of a function of the program: not supported");
        else {
            const u64 v = t.kind == Target::Absolute ? t.at + u64(addend) : 0;
            std::memcpy(to.data.data() + at, &v, 8);
        }
    }
    void outside(i32 g, u32 at, StringView name, i64 addend, Ftlx::Slot::Kind kind) {
        Ftlx::Slot s;
        s.symbol = String(name), s.addend = addend, s.global = g, s.offset = at, s.kind = kind;
        if (kind == s.Address || kind == s.Jump) m.globals[g].relocs.push_back({at, -1, -1, -1});
        ext(m).slots.push_back(std::move(s));
    }
    // What a relocation names: a place in the program, or a symbol of a library.
    struct Named {
        Target to;
        bool out = false;
        const Ftlx::LibraryData* data = nullptr;
        StringView key;
    };
    Named resolve(const Input& in, u32 k) {
        const Elf::Symbol& s = in.elf->symbols[k];
        if (s.bind == Elf::Local) {
            if (s.section != Elf::Absolute && s.section && !in.places[s.section].to.kind)
                in.elf->bad(in.places[s.section].twice ? "it uses its own copy of something another file has too"
                                                       : "it uses section "
                            + String(in.elf->name(in.elf->sections[s.section])) + ", which is not linked");
            return {in_section(in, s.section, s.value), false, nullptr, {}};
        }
#if defined(FTL_ARCH_A64)
        if (s.name == "_GLOBAL_OFFSET_TABLE_") return {{Target::Data, small_got(), 0}, false, nullptr, {}};
#endif
        if (auto it = names.find(s.name); it != names.end()) {
            // (in a library, a variable that other modules may have too keeps its name: all use the first one loaded)
            const Definition& d = it->second;
            const bool shared = Ftlx::dyn.shared && !d.hidden && !s.hidden && d.to.kind == Target::Data
                && (d.weak || (!Ftlx::apple && !m.globals[d.to.index].tls));  // (macOS: only weak names)
            return {shared ? Target() : d.to, shared, nullptr, s.name};
        }
        if (const Ftlx::Library* l = library(s.name)) {
            auto d = l->data.find(String(s.name));
            return {{}, true, d == l->data.end() ? nullptr : &d->second, s.name};
        }
        if (Ftlx::dyn.shared && !s.hidden && !s.name.empty())
            return {{}, true, nullptr, s.name};  // (the loader looks for it)
        if (s.bind != Elf::Weak) {
            auto& in_files = missing[s.name];
            if (!contains(in_files, &in)) in_files.push_back(&in);
        }
        return {{}, false, nullptr, s.name};  // (null)
    }
    i32 got_of(const Named& n, const Target& t) {
        auto [it, fresh] = got.try_emplace(word_of(n, t), -1);
        if (!fresh) return it->second;
        const i32 g = it->second = words(".got", 1);
        if (n.out) outside(g, 0, n.key, 0, Ftlx::Slot::Address);
        else address(g, 0, t, 0);
        return g;
    }
    // Code that calls or names a function of a library directly gets a jump to it. That one's address is the function's
    // in the whole program if the code may compare it.
    Target stub(StringView name, bool address_taken) {
        auto [it, fresh] = stubs.try_emplace(name, 0);
        if (fresh) {
            fill_up(16);
            it->second = text.size();
            const i32 g = words(".got.plt", 1);
            outside(g, 0, name, 0, Ftlx::Slot::Jump);
            jump_through({Target::Data, g, 0});
        }
        const Target t{Target::Text, 0, stubs[name]};
        if (address_taken) ext(m).foreign.canonical[String(name)] = fn(t.at);
        return t;
    }
    // Code that reads a variable of a library directly: the program gets the variable, and the library uses that one.
    Target copied(StringView name, const Ftlx::LibraryData& d) {
        for (const auto& c : ext(m).foreign.copies)
            if (contains(c.names, String(name))) return {Target::Data, c.global, 0};
        const Ftlx::Library& l = *library(name);
        Ftlx::ForeignCopy c;
        c.global = global(".copy", u32(d.size), 32);
        c.names.push_back(String(name));
        for (const auto& [other, x] : l.data)
            if (x.value == d.value && other != name) c.names.push_back(other);
        std::sort(c.names.begin() + 1, c.names.end());
        ext(m).foreign.copies.push_back(std::move(c));
        return {Target::Data, ext(m).foreign.copies.back().global, 0};
    }
    void fix(Target at, Fix::Kind kind, Target to, i64 addend, const String* from = nullptr) {
        ext(m).foreign.fixes.push_back({at, to, addend, kind, from});
    }

    // One relocation, and what it needs (fill: relocations_x64.cpp, relocations_arm64.cpp).
    void jump_through(Target word);
    struct Use {
        ForeignLink& l;
        const Elf& e;
        const Elf::Reloc& r;
        StringView shown;
        u64 left;  // bytes of the section from here on
        Target at;
        Named n;
        Target t = n.to;
        u64 made_from = 1, made_to = 0;  // those of the relocations after it that are done with it

        void fill();
        [[noreturn]] void no(const char* why) const {
            e.bad("relocation " + std::to_string(r.type) + " of '" + String(shown) + "': " + why);
        }
        void fix(Fix::Kind kind, Target to, i64 addend) { l.fix(at, kind, to, addend, &e.path); }
        void fix(Fix::Kind kind) { fix(kind, t, r.addend); }
        void direct(bool call) {  // the code has the address itself
            if (!n.out) return;
            if (Ftlx::dyn.shared && !call) no("compile it with -fPIC to use it in a shared library");
            t = n.data && !call ? l.copied(n.key, *n.data) : l.stub(n.key, !call);
        }
        void direct(Fix::Kind kind, bool call = false) { direct(call), fix(kind); }
        void word() {  // 8 bytes with an address
            if (at.kind != Target::Data) return direct(Fix::Abs64);
            if (n.out) l.outside(at.index, u32(at.at), n.key, r.addend, Ftlx::Slot::Address);
            else l.address(at.index, u32(at.at), t, r.addend);
        }
        void is_tls() {
            if (n.out) return;
            if (t.kind != Target::Data || !l.m.globals[t.index].tls) no("not a thread-local variable");
            ext(l.m).foreign.keep.push_back(t.index);  // (the program's own may be used by nothing but this)
        }
        void own_tls(const char* why) {  // code that knows the distance from the thread's pointer
            is_tls();
            if (Ftlx::dyn.shared || n.out) no(why);
        }
        bool local_exec() const { return !n.out && !Ftlx::dyn.shared && at.kind == Target::Text; }
        i32 offset_word() {  // has that distance
            own_tls(
                "a thread-local variable of a library, or in one: compile it with -fPIC -ftls-model=global-dynamic");
            auto [it, fresh] = l.got_offset.try_emplace(word_of(n, t), -1);
            if (!fresh) return it->second;
            const i32 g = it->second = l.words(".got.tls", 1);
            l.fix({Target::Data, g, 0}, Fix::TpOff64, t, 0, &e.path);
            return g;
        }
        i32 module_pair() {  // {module, offset}
            auto [it, fresh] = l.got_pair.try_emplace(word_of(n, t), -1);
            if (!fresh) return it->second;
            const i32 g = it->second = l.words(".got.tls", 2);
            if (n.out) {
                l.outside(g, 0, n.key, 0, Ftlx::Slot::TlsModule), l.outside(g, 8, n.key, 0, Ftlx::Slot::TlsOffset);
            } else {
                l.own_module(g, t.index);
                l.fix({Target::Data, g, 8}, Fix::DtpOff64, t, 0, &e.path);
            }
            return g;
        }
    };
    static u32 reloc_bytes(u32 type);
    void relocate(const Input& in, const Elf::Section& s) {
        const Elf& e = *in.elf;
        if (s.info >= e.sections.size()) e.bad("damaged relocations");
        const Place& p = in.places[s.info];
        if (!p.to.kind) return;
        const Elf::Section& of = e.sections[s.info];
        const StringView list = e.bytes(s);
        u64 made_from = 1, made_to = 0;
        const bool frames =
            e.name(of) == ".eh_frame";  // (what it says of functions that are taken from another file stays 0)
        for (usize k = 0; k + 24 <= list.size(); k += 24) {
            Elf::Reloc r;
            std::memcpy(&r, list.data() + k, 24);
            if (!r.type) continue;
            if (r.symbol >= e.symbols.size()) e.bad("damaged relocations");
            if (const Elf::Symbol& to = e.symbols[r.symbol]; frames && to.bind == Elf::Local && to.section
                && to.section < in.places.size() && !in.places[to.section].to.kind)
                continue;
            if (r.at >= made_from && r.at <= made_to) continue;
            if (r.at > of.size || of.size - r.at < reloc_bytes(r.type) || of.type == Elf::Nobits)
                e.bad("damaged relocations");
            Target at = p.to;
            at.at += r.at;
            Use use{*this, e, r, e.symbols[r.symbol].name, of.size - r.at, at, resolve(in, r.symbol)};
            use.fill();
            if (use.made_to) made_from = use.made_from, made_to = use.made_to;
        }
    }
    void own_module(i32 g, i32 own) {
        Ftlx::Slot s;
        s.global = g, s.offset = 0, s.kind = s.TlsModule, s.own = own;
        ext(m).slots.push_back(std::move(s));
    }
    [[maybe_unused]] i32 any_tls() {
        for (const Input& in : inputs)
            for (const Place& p : in.places)
                if (p.to.kind == Target::Data && m.globals[p.to.index].tls) return p.to.index;
        fatal("internal: a thread-local variable without its section");
    }

    // Functions that run before main and after exit: one array each, by priority, then in the order of the files.
    void arrays() {
        if (Ftlx::apple) return;  // (the loader goes through all sections of their type)
        struct Part {
            u32 priority;
            i32 global;
        };
        for (const bool init : {true, false}) {
            Vec<Part> parts;
            if (pieces[init] >= 0)
                parts.push_back({0, pieces[init]});  // (first; at the end the array is run backwards)
            for (const Input& in : inputs)
                for (usize k = 0; k < in.places.size(); ++k) {
                    const Elf::Section& s = in.elf->sections[k];
                    const StringView name = in.elf->name(s), base = init ? ".init_array" : ".fini_array";
                    if (name.starts_with(init ? ".ctors" : ".dtors") && s.size)
                        in.elf->bad("section " + String(name) + ": not supported");
                    if (in.places[k].to.kind != Target::Data
                        || !(s.type == (init ? Elf::InitArray : Elf::FiniArray) || name.starts_with(base)))
                        continue;
                    const StringView rest = name.size() > base.size() + 1 ? name.substr(base.size() + 1) : StringView();
                    parts.push_back({rest.empty() ? 65536u : u32(std::strtoul(String(rest).c_str(), nullptr, 10)),
                        in.places[k].to.index});
                }
            if (parts.empty()) continue;
            if (!Ftlx::dyn.system || Ftlx::dyn.shared)
                fatal(
                    "object files of another compiler with functions that run before main or at the end: only in a program and with --libc=system");
            std::ranges::stable_sort(parts, {}, [](const Part& p) { return p.priority; });
            usize n = 0;
            for (const Part& p : parts) n += m.globals[p.global].data.size() / 8;
            const i32 all = words(init ? ".init_array" : ".fini_array", u32(n));
            u32 at = 0;
            for (const Part& p : parts) {
                Global& from = m.globals[p.global];
                if (from.data.size() % 8) fatal("damaged .init_array");
                for (Global::Reloc r : from.relocs) r.offset += at, m.globals[all].relocs.push_back(r);
                for (Ftlx::Slot& s : ext(m).slots)
                    if (s.global == p.global) s.global = all, s.offset += at;
                from.relocs.clear();
                at += u32(from.data.size());
            }
            (init ? ext(m).foreign.init : ext(m).foreign.fini) = all;
        }
    }

    // A library from ftlc's files: the link's source (object_link/link.cpp) has functions of its own for what the
    // loader calls by these names.
    void start_functions() {
        for (const char* what : {"std_init", "tls_init", "tls_fini"}) {
            const String own = "_ftlx_link_" + String(what);
            auto by = std::ranges::find(ext(m).exports, own, [](const auto& e) { return e.first; });
            if (by == ext(m).exports.end()) continue;
            const usize k = by->second;
            ext(m).exports.erase(by);
            for (auto& e : ext(m).exports)
                if (e.first == "__ftl_x_" + String(what)) e.second = k;
        }
    }
    // What the loader has to find: for a library all that isn't hidden, for a program what its libraries ask for or
    // have too, or all (-rdynamic).
    void offer() {
        UnorderedSet<StringView> asked, done;
        for (const Ftlx::Library& l : Ftlx::dyn.libs)
            if (!l.object) asked.insert(l.needs.begin(), l.needs.end());
        const bool all = Ftlx::dyn.shared || Ftlx::dyn.export_all;
        for (const Input& in : inputs)
            for (const Elf::Symbol& s : in.elf->symbols) {
                if (!defines(s) || s.hidden || !(all || asked.contains(s.name) || library(s.name))) continue;
                auto it = names.find(s.name);
                if (it == names.end() || it->second.from != &in.object->path || !done.insert(s.name).second) continue;
                const Target t = it->second.to;
                if (t.kind == Target::Text) ext(m).exports.push_back({String(s.name), fn(t.at)});
                else if (t.kind == Target::Data) ext(m).foreign.vars.push_back({String(s.name), t.index, t.at, s.size});
                if (Ftlx::apple && it->second.weak) ext(m).weak.insert(String(s.name));
            }
    }

    // The program's own uses of their names.
    void settle_program() {
        Vec<Ftlx::Slot> open;
        for (Ftlx::Slot& s : ext(m).slots) {
            auto it = s.symbol.empty() ? names.end() : names.find(s.symbol);
            if (it == names.end()) {
                open.push_back(std::move(s));
                continue;
            }
            const Target t = it->second.to;
            if (s.kind == s.Address) {
                erase_if(m.globals[s.global].relocs, [&](const Global::Reloc& r) {
                    return r.offset == s.offset && r.string_index < 0 && r.global_index < 0 && r.addend == -1;
                });
                address(s.global, s.offset, t, s.addend);
            } else if (s.kind == s.TlsModule && t.kind == Target::Data) {
                s.own = t.index, s.symbol.clear();
                open.push_back(std::move(s));
            } else if (s.kind == s.TlsOffset && t.kind == Target::Data) {
                fix({Target::Data, s.global, s.offset}, Fix::DtpOff64, t, 0);
            } else {
                fatal("'%s' is a thread-local variable in one file and none in the other", s.symbol.c_str());
            }
        }
        ext(m).slots = std::move(open);
    }

    void run() {
        for (const Ftlx::ForeignObject& o : Ftlx::dyn.objects_of_others) add(o);
        select();
        for (Input& in : inputs) choose_groups(in);
        start_functions();
        reach();
        for (Input& in : inputs) place(in);
        join_pieces();
        define_all();
        if (failed) std::exit(1);
        settle_program();
        for (const Input& in : inputs)
            for (const Elf::Section& s : in.elf->sections) {
                if (s.type == Elf::Rel) in.elf->bad("relocations of a kind this processor doesn't have");
                if (s.type == Elf::Rela) relocate(in, s);
            }
        for (const auto& [name, in_files] : missing)
            std::fprintf(stderr, "ftlc: error: undefined reference to '%s' in %s\n", String(name).c_str(),
                in_files[0]->object->path.c_str());
        if (!missing.empty()) std::exit(1);
        arrays();
        // Only what a shared library asks for, or has too, is offered to the loader: the rest was for these files.
        if (!Ftlx::dyn.shared && !Ftlx::dyn.export_all) {
            UnorderedSet<StringView> asked;
            for (const Ftlx::Library& l : Ftlx::dyn.libs)
                if (!l.object) asked.insert(l.needs.begin(), l.needs.end());
            auto drop = [&](const auto& e) { return !asked.contains(e.first) && !library(e.first); };
            erase_if(ext(m).exports, drop), erase_if(ext(m).var_exports, drop);
        }
        offer();
    }
};

#if defined(FTL_ARCH_A64)
#include "interop/object_link/relocations_arm64.cpp"
#else
#include "interop/object_link/relocations_x64.cpp"
#endif

// Behind the program's code.
template <class Code> static void foreign_text(Code& code, LinkImage& link, IR::Module& m, const ForeignLink& x) {
    constexpr usize unit = sizeof code[0];
    while (code.size() * unit % x.text_align)
        code.push_back(std::remove_cvref_t<decltype(code[0])>(Ftlx::arm64 ? 0 : 0xCC));
    link.code_align = max(link.code_align, x.text_align);
    const usize base = code.size() * unit;
    ext(m).foreign.text = base;
    code.resize(code.size() + (x.text.size() + unit - 1) / unit);
    if (!x.text.empty()) std::memcpy(&code[base / unit], x.text.data(), x.text.size());
    for (const auto& [f, at] : ext(m).foreign.fns) f->text_pos = isize(base + at);
    if (!link.symbols && !link.debug) return;
    for (const auto& in : x.inputs)
        for (const Ftlx::Elf::Symbol& s : in.elf->symbols) {
            if (s.type != Ftlx::Elf::Func || !s.section || s.section >= in.places.size()
                || in.places[s.section].to.kind != Ftlx::ForeignTarget::Text)
                continue;
            Function* f = arena().make<Function>();
            f->name = String(s.name), f->text_pos = isize(base + in.places[s.section].to.at + s.value);
            m.funcs.push_back(f);
        }
}

}
}
