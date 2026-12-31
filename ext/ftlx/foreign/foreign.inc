// ftlc-ext: included in arch/x64/codegen.cpp before Executable::write. Links the object files of other compilers.
// Their data sections become globals of the program and their code stands behind the program's, so that the ELF writer lays all of it
// out as it does the rest. Words of 8 bytes are the relocations and slots it knows; what else has to be filled in is a ForeignFix.

struct FtlxForeign {
    using Elf = Ftlx::Elf;
    using Target = Ftlx::ForeignTarget;
    using Fix = Ftlx::ForeignFix;
    struct Definition {
        Target to;
        bool weak = false;
        const String* from = nullptr;
    };
    struct Place {
        Target to;  // Null: the section is left out
        bool twice = false;  // another file's copy is used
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
    UnorderedMap<StringView, Definition> names;
    UnorderedMap<u64, usize> fn_at;  // place in the text -> its number in m.ext.fns
    UnorderedMap<StringView, i32> got, got_tls, got_pair;
    UnorderedMap<StringView, u64> stubs;
    UnorderedMap<StringView, Vec<const Input*>> missing;
    UnorderedSet<StringView> groups;
    i32 own_pair = -1;

    explicit FtlxForeign(IR::Module& module) : m(module) {}

    i32 global(const char* name, u32 size, u32 align) {
        Global& g = m.globals.emplace_back();
        g.name = name, g.size = size, g.align = max(align, 1u);
        m.ext.foreign.keep.push_back(i32(m.globals.size()) - 1);
        return i32(m.globals.size()) - 1;
    }
    i32 words(const char* name, u32 count) {
        const i32 g = global(name, count * 8, 8);
        m.globals[g].zero = false, m.globals[g].data.resize(usize{count} * 8, 0);
        return g;
    }
    usize fn(u64 at) {
        auto [it, fresh] = fn_at.try_emplace(at, m.ext.fns.size());
        if (fresh) {
            Function* f = arena().make<Function>();
            m.ext.fns.push_back(f), m.ext.foreign.fns.push_back({f, at});
        }
        return it->second;
    }
    static const Ftlx::Library* library(StringView name) {
        const String n(name);
        for (const Ftlx::Library& l : Ftlx::dyn.libs)
            if (!l.object && l.defines.contains(n)) return &l;
        return nullptr;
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
        for (const auto& [name, k] : m.ext.exports) have.insert(name);
        for (const auto& [name, g] : m.ext.var_exports) have.insert(name);
        for (const Ftlx::Slot& s : m.ext.slots)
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
                if (auto it = member.find(open[k]); it != member.end() && !inputs[it->second].used) take(inputs[it->second]);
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

    // Where their sections stand.
    void place(Input& in) {
        const Elf& e = *in.elf;
        in.places.resize(e.sections.size());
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
        for (usize k = 0; k < e.sections.size(); ++k) {
            const Elf::Section& s = e.sections[k];
            if (!(s.flags & Elf::Alloc) || s.type == Elf::Note || in.places[k].twice) continue;
            const StringView name = e.name(s);
            if (name == ".eh_frame" && !Ftlx::dyn.system) continue;  // (nobody reads it)
            if (name == ".init" || name == ".fini") continue;  // (pieces)
            if (s.type == Elf::PreinitArray && s.size) e.bad("section " + String(name) + ": not supported");
            if (s.size > 0x7fffffff || s.align > 4096) e.bad("section " + String(name) + ": too large, or aligned to more than 4096 bytes");
            const u32 align = max(u32(s.align), 1u);
            const StringView bytes = e.bytes(s);
            if (s.flags & Elf::Exec) {
                if (s.flags & Elf::Write) e.bad("section " + String(name) + ": code that can be written");
                while (text.size() % align) text.push_back(0xCC);
                text_align = max(text_align, align);
                in.places[k].to = {Target::Text, 0, text.size()};
                text.insert(text.end(), bytes.begin(), bytes.end());
                continue;
            }
            const i32 g = global(".foreign", u32(s.size), align);
            Global& to = m.globals[g];
            to.zero = s.type == Elf::Nobits, to.tls = s.flags & Elf::Tls, to.readonly = !(s.flags & (Elf::Write | Elf::Tls));
            to.data.assign(bytes.begin(), bytes.end());
            in.places[k].to = {Target::Data, g, 0};
            if (name == ".eh_frame") m.ext.frames.push_back(g);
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
                        while (text.size() % 16) text.push_back(0xCC);
                        any = true, start = text.size();
                        text.insert(text.end(), {0x48, 0x83, 0xEC, 0x08});  // sub $8,%rsp
                    }
                    while (text.size() % max<u64>(s.align, 1)) text.push_back(0x90);
                    in.places[k].to = {Target::Text, 0, text.size()};
                    const StringView bytes = in.elf->bytes(s);
                    text.insert(text.end(), bytes.begin(), bytes.end());
                }
            if (!any) continue;
            text.insert(text.end(), {0x48, 0x83, 0xC4, 0x08, 0xC3});  // add $8,%rsp; ret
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
            std::fprintf(stderr, "ftlc: error: '%s' is defined in both %s and %s\n", String(name).c_str(), was.from->c_str(), d.from->c_str());
            failed = true;
        }
        if (was.weak && !d.weak) was = d;
    }
    bool failed = false;
    void define_all() {
        static const String program = "the program";
        for (const auto& [name, k] : m.ext.exports) define(name, {{Target::Fn, i32(k), 0}, m.ext.weak.contains(name), &program});
        for (const auto& [name, g] : m.ext.var_exports) define(name, {{Target::Data, g, 0}, m.ext.weak.contains(name), &program});
        struct Size {
            u64 size, align;
        };
        UnorderedMap<StringView, Size> common;  // int x; in C without -fno-common
        Vec<StringView> order;
        for (const Input& in : inputs)
            for (const Elf::Symbol& s : in.elf->symbols) {
                if (!defines(s)) continue;
                if (s.type == Elf::Ifunc) in.elf->bad("'" + String(s.name) + "' is chosen when the program starts (ifunc): not supported");
                if (s.section == Elf::Common) {
                    auto [it, fresh] = common.try_emplace(s.name, Size{s.size, s.value});
                    if (fresh) order.push_back(s.name);
                    it->second = {max(it->second.size, s.size), max(it->second.align, s.value)};
                } else if (s.section == Elf::Absolute || !in.places[s.section].twice) {
                    define(s.name, {in_section(in, s.section, s.value), s.bind == Elf::Weak, &in.object->path});
                }
            }
        for (StringView n : order)
            if (!names.contains(n)) names[n] = {{Target::Data, global(".common", u32(common[n].size), u32(common[n].align)), 0}, false, &program};
        if (!names.contains("__dso_handle")) names["__dso_handle"] = {{Target::Data, global("__dso_handle", 8, 8), 0}, false, &program};
        // The first and last byte of the sections whose names are C identifiers.
        for (Input& in : inputs)
            for (const Elf::Symbol& s : in.elf->symbols)
                if (s.section == Elf::Undefined && !names.contains(s.name) && (s.name.starts_with("__start_") || s.name.starts_with("__stop_")))
                    if (const StringView of = s.name.substr(s.name.starts_with("__start_") ? 8 : 7); any_of(inputs, [&](const Input& x) {
                            return any_of(x.elf->sections, [&](const Elf::Section& y) { return x.elf->name(y) == of; });
                        }))
                        in.elf->bad("it asks for the bounds of section " + String(of) + " (" + String(s.name) + "): not supported");
    }

    // Words with addresses.
    void address(i32 g, u32 at, Target t, i64 addend) {
        Global& to = m.globals[g];
        if (t.kind == Target::Text) to.relocs.push_back({at, -1, -1, i64(fn(t.at + u64(addend)))});
        else if (t.kind == Target::Fn && !addend) to.relocs.push_back({at, -1, -1, t.index});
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
        m.ext.slots.push_back(std::move(s));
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
                in.elf->bad(in.places[s.section].twice
                                ? "it uses its own copy of something another file has too"
                                : "it uses section " + String(in.elf->name(in.elf->sections[s.section])) + ", which is not linked");
            return {in_section(in, s.section, s.value), false, nullptr, {}};
        }
        if (auto it = names.find(s.name); it != names.end()) return {it->second.to, false, nullptr, s.name};
        if (const Ftlx::Library* l = library(s.name)) {
            auto d = l->data.find(String(s.name));
            return {{}, true, d == l->data.end() ? nullptr : &d->second, s.name};
        }
        if (s.bind != Elf::Weak) {
            auto& in_files = missing[s.name];
            if (!contains(in_files, &in)) in_files.push_back(&in);
        }
        return {{}, false, nullptr, s.name};  // (null)
    }
    i32 got_of(const Named& n, const Target& t) {
        auto fill = [&](i32 g) {
            if (n.out) outside(g, 0, n.key, 0, Ftlx::Slot::Address);
            else address(g, 0, t, 0);
            return g;
        };
        if (n.key.empty()) return fill(words(".got", 1));
        auto [it, fresh] = got.try_emplace(n.key, -1);
        if (fresh) it->second = fill(words(".got", 1));
        return got[n.key];
    }
    // Code that calls or names a function of a library directly gets a jump to it. That one's address is the function's in the whole
    // program if the code may compare it.
    Target stub(StringView name, bool address_taken) {
        auto [it, fresh] = stubs.try_emplace(name, 0);
        if (fresh) {
            while (text.size() % 16) text.push_back(0xCC);
            it->second = text.size();
            const i32 g = words(".got.plt", 1);
            outside(g, 0, name, 0, Ftlx::Slot::Jump);
            text.insert(text.end(), {0xFF, 0x25, 0, 0, 0, 0});
            fix({Target::Text, 0, it->second + 2}, Fix::Pc32, {Target::Data, g, 0}, -4);
        }
        const Target t{Target::Text, 0, stubs[name]};
        if (address_taken) m.ext.foreign.canonical[String(name)] = fn(t.at);
        return t;
    }
    // Code that reads a variable of a library directly: the program gets the variable, and the library uses that one.
    Target copied(StringView name, const Ftlx::LibraryData& d) {
        for (const auto& c : m.ext.foreign.copies)
            if (contains(c.names, String(name))) return {Target::Data, c.global, 0};
        const Ftlx::Library& l = *library(name);
        Ftlx::ForeignCopy c;
        c.global = global(".copy", u32(d.size), 32);
        c.names.push_back(String(name));
        for (const auto& [other, x] : l.data)
            if (x.value == d.value && other != name) c.names.push_back(other);
        std::sort(c.names.begin() + 1, c.names.end());
        m.ext.foreign.copies.push_back(std::move(c));
        return {Target::Data, m.ext.foreign.copies.back().global, 0};
    }
    void fix(Target at, Fix::Kind kind, Target to, i64 addend, const String* from = nullptr) { m.ext.foreign.fixes.push_back({at, to, addend, kind, from}); }

    void relocate(const Input& in, const Elf::Section& s) {
        const Elf& e = *in.elf;
        if (s.info >= e.sections.size()) e.bad("damaged relocations");
        const Place& p = in.places[s.info];
        if (!p.to.kind) return;
        const Elf::Section& of = e.sections[s.info];
        const StringView list = e.bytes(s);
        const bool frames = e.name(of) == ".eh_frame";  // (what it says of functions that are taken from another file stays 0)
        for (usize k = 0; k + 24 <= list.size(); k += 24) {
            Elf::Reloc r;
            std::memcpy(&r, list.data() + k, 24);
            if (r.symbol >= e.symbols.size() || !r.type) {
                if (!r.type) continue;
                e.bad("damaged relocations");
            }
            if (const Elf::Symbol& to = e.symbols[r.symbol];
                frames && to.bind == Elf::Local && to.section && to.section < in.places.size() && !in.places[to.section].to.kind)
                continue;
            const bool wide = r.type == 1 || r.type == 17 || r.type == 18 || r.type == 24;
            if (r.at > of.size || of.size - r.at < (wide ? 8 : r.type >= 12 && r.type <= 15 ? 1 : 4) || of.type == Elf::Nobits) e.bad("damaged relocations");
            Target at = p.to;
            at.at += r.at;
            Named n = resolve(in, r.symbol);
            Target t = n.to;
            const String shown = String(e.symbols[r.symbol].name);
            auto no = [&](const char* why) { e.bad("relocation " + std::to_string(r.type) + " of '" + shown + "': " + why); };
            auto direct = [&](bool call) {  // the code has the address itself
                if (!n.out) return;
                if (Ftlx::dyn.shared && !call) no("compile it with -fPIC to use it in a shared library");
                t = n.data && !call ? copied(n.key, *n.data) : stub(n.key, !call);
            };
            auto far = [&](i32 g) {  // it has the distance to a word
                fix(at, Fix::Pc32, {Target::Data, g, 0}, r.addend, &e.path);
            };
            auto is_tls = [&] {
                if (!n.out && !(t.kind == Target::Data && m.globals[t.index].tls)) no("not a thread-local variable");
            };
            switch (r.type) {
                case 1:  // 64
                    if (at.kind == Target::Data) {
                        if (n.out) outside(at.index, u32(at.at), n.key, r.addend, Ftlx::Slot::Address);
                        else address(at.index, u32(at.at), t, r.addend);
                        break;
                    }
                    direct(false);
                    fix(at, Fix::Abs64, t, r.addend, &e.path);
                    break;
                case 2: direct(false), fix(at, Fix::Pc32, t, r.addend, &e.path); break;   // PC32
                case 4: direct(true), fix(at, Fix::Pc32, t, r.addend, &e.path); break;    // PLT32
                case 24: direct(false), fix(at, Fix::Pc64, t, r.addend, &e.path); break;  // PC64
                case 10: direct(false), fix(at, Fix::Abs32, t, r.addend, &e.path); break;
                case 11: direct(false), fix(at, Fix::Abs32S, t, r.addend, &e.path); break;
                case 9: case 41: case 42: far(got_of(n, t)); break;  // GOTPCREL, GOTPCRELX, REX_GOTPCRELX
                case 19: {  // TLSGD: {module, offset}
                    is_tls();
                    auto [it, fresh] = got_pair.try_emplace(n.key.empty() ? StringView() : n.key, -1);
                    if (fresh || n.key.empty()) {
                        const i32 g = it->second = words(".got.tls", 2);
                        if (n.out) {
                            outside(g, 0, n.key, 0, Ftlx::Slot::TlsModule), outside(g, 8, n.key, 0, Ftlx::Slot::TlsOffset);
                        } else {
                            own_module(g);
                            fix({Target::Data, g, 8}, Fix::DtpOff64, t, 0, &e.path);
                        }
                    }
                    far(it->second);
                    break;
                }
                case 20:  // TLSLD
                    if (own_pair < 0) own_pair = words(".got.tls", 2), own_module(own_pair);
                    far(own_pair);
                    break;
                case 21: is_tls(), fix(at, Fix::DtpOff32, t, r.addend, &e.path); break;
                case 17: is_tls(), fix(at, Fix::DtpOff64, t, r.addend, &e.path); break;
                case 22: {  // GOTTPOFF
                    is_tls();
                    if (Ftlx::dyn.shared || n.out) no("a thread-local variable of a library, or in one: compile it with -fPIC -ftls-model=global-dynamic");
                    const i32 g = words(".got.tls", 1);
                    fix({Target::Data, g, 0}, Fix::TpOff64, t, 0, &e.path);
                    far(g);
                    break;
                }
                case 23:  // TPOFF32
                    is_tls();
                    if (Ftlx::dyn.shared || n.out) no("a thread-local variable of a library, or in one: compile it with -fPIC");
                    fix(at, Fix::TpOff32, t, r.addend, &e.path);
                    break;
                default: no("FTLC doesn't know this kind");
            }
        }
    }
    void own_module(i32 g) {
        Ftlx::Slot s;
        s.global = g, s.offset = 0, s.kind = s.TlsModule, s.own = any_tls();
        m.ext.slots.push_back(std::move(s));
    }
    i32 any_tls() {
        for (const Input& in : inputs)
            for (const Place& p : in.places)
                if (p.to.kind == Target::Data && m.globals[p.to.index].tls) return p.to.index;
        fatal("internal: a thread-local variable without its section");
    }

    // Functions that run before main and after exit: one array each, by priority, then in the order of the files.
    void arrays() {
        struct Part {
            u32 priority;
            i32 global;
        };
        for (const bool init : {true, false}) {
            Vec<Part> parts;
            if (pieces[init] >= 0) parts.push_back({0, pieces[init]});  // (first; at the end the array is run backwards)
            for (const Input& in : inputs)
                for (usize k = 0; k < in.places.size(); ++k) {
                    const Elf::Section& s = in.elf->sections[k];
                    const StringView name = in.elf->name(s), base = init ? ".init_array" : ".fini_array";
                    if (name.starts_with(init ? ".ctors" : ".dtors") && s.size) in.elf->bad("section " + String(name) + ": not supported");
                    if (in.places[k].to.kind != Target::Data || !(s.type == (init ? Elf::InitArray : Elf::FiniArray) || name.starts_with(base))) continue;
                    const StringView rest = name.size() > base.size() + 1 ? name.substr(base.size() + 1) : StringView();
                    parts.push_back({rest.empty() ? 65536u : u32(std::strtoul(String(rest).c_str(), nullptr, 10)), in.places[k].to.index});
                }
            if (parts.empty()) continue;
            if (!Ftlx::dyn.system || Ftlx::dyn.shared)
                fatal("object files of another compiler with functions that run before main or at the end: only in a program and with --libc=system");
            std::ranges::stable_sort(parts, {}, [](const Part& p) { return p.priority; });
            usize n = 0;
            for (const Part& p : parts) n += m.globals[p.global].data.size() / 8;
            const i32 all = words(init ? ".init_array" : ".fini_array", u32(n));
            u32 at = 0;
            for (const Part& p : parts) {
                Global& from = m.globals[p.global];
                if (from.data.size() % 8) fatal("damaged .init_array");
                for (Global::Reloc r : from.relocs) r.offset += at, m.globals[all].relocs.push_back(r);
                for (Ftlx::Slot& s : m.ext.slots)
                    if (s.global == p.global) s.global = all, s.offset += at;
                from.relocs.clear();
                at += u32(from.data.size());
            }
            (init ? m.ext.foreign.init : m.ext.foreign.fini) = all;
        }
    }

    // The program's own uses of their names.
    void settle_program() {
        Vec<Ftlx::Slot> open;
        for (Ftlx::Slot& s : m.ext.slots) {
            auto it = s.symbol.empty() ? names.end() : names.find(s.symbol);
            if (it == names.end()) {
                open.push_back(std::move(s));
                continue;
            }
            const Target t = it->second.to;
            if (s.kind == s.Address) {
                erase_if(m.globals[s.global].relocs,
                    [&](const Global::Reloc& r) { return r.offset == s.offset && r.string_index < 0 && r.global_index < 0 && r.addend == -1; });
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
        m.ext.slots = std::move(open);
    }

    void run() {
        for (const Ftlx::ForeignObject& o : Ftlx::dyn.objects_of_others) add(o);
        select();
        for (Input& in : inputs) place(in);
        join_pieces();
        define_all();
        if (failed) std::exit(1);
        settle_program();
        for (const Input& in : inputs)
            for (const Elf::Section& s : in.elf->sections) {
                if (s.type == Elf::Rel) in.elf->bad("relocations of a kind x86-64 doesn't have");
                if (s.type == Elf::Rela) relocate(in, s);
            }
        for (const auto& [name, in_files] : missing)
            std::fprintf(stderr, "ftlc: error: undefined reference to '%s' in %s\n", String(name).c_str(), in_files[0]->object->path.c_str());
        if (!missing.empty()) std::exit(1);
        arrays();
        // Only what a shared library asks for, or has too, is offered to the loader: the rest was for these files.
        if (!Ftlx::dyn.shared && !Ftlx::dyn.export_all) {
            UnorderedSet<StringView> asked;
            for (const Ftlx::Library& l : Ftlx::dyn.libs)
                if (!l.object) asked.insert(l.needs.begin(), l.needs.end());
            auto drop = [&](const auto& e) { return !asked.contains(e.first) && !library(e.first); };
            erase_if(m.ext.exports, drop), erase_if(m.ext.var_exports, drop);
        }
    }
};

// Behind the program's code.
static void ftlx_foreign_text(Image& img, IR::Module& m, const FtlxForeign& x) {
    while (img.a.code.size() % x.text_align) img.a.code.push_back(0xCC);
    img.link.code_align = max(img.link.code_align, x.text_align);
    const usize base = img.a.code.size();
    m.ext.foreign.text = base;
    img.a.code.resize(base + x.text.size());
    if (!x.text.empty()) std::memcpy(img.a.code.data() + base, x.text.data(), x.text.size());
    for (const auto& [f, at] : m.ext.foreign.fns) f->text_pos = isize(base + at);
    if (!img.link.symbols && !img.link.debug) return;
    for (const auto& in : x.inputs)
        for (const Ftlx::Elf::Symbol& s : in.elf->symbols) {
            if (s.type != Ftlx::Elf::Func || !s.section || s.section >= in.places.size() || in.places[s.section].to.kind != Ftlx::ForeignTarget::Text) continue;
            Function* f = arena().make<Function>();
            f->name = String(s.name), f->text_pos = isize(base + in.places[s.section].to.at + s.value);
            m.funcs.push_back(f);
        }
}
