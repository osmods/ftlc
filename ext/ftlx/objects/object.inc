// ftlc-ext: included in arch/x64/codegen.cpp before Executable::write. Real .o files: the module as it is
// when all machine code is made, and the link that adds such modules to a program.

// Follows all references from the functions in `work` and the globals in `data` (marked in `live`): `work` gets every function
// reached. `stays` names the copy of a function that is used.
static void ftlx_reach(IR::Module& m, Vec<Function*>& work, Vec<u8>& live, Vec<i32>& data, auto stays) {
    UnorderedSet<const Function*> seen(work.begin(), work.end());
    auto reach_global = [&](i32 g) {
        if (g >= 0 && !live[g]) live[g] = 1, data.push_back(g);
    };
    auto reach = [&](Function* f) {
        if (f && seen.insert(f).second) work.push_back(f);
    };
    for (usize i = 0; i < work.size() || !data.empty();) {
        if (!data.empty()) {
            for (const Global::Reloc& r : m.globals[take_back(data)].relocs)
                if (r.global_index >= 0) reach_global(r.global_index);
                else if (r.string_index < 0 && r.addend >= 0) reach(m.ext.fns[usize(r.addend)]);
            continue;
        }
        Function* f = work[i++];
        FuncCode& c = *static_cast<FuncCode*>(f->code);
        for (SymReloc& r : c.abs)
            if (!r.is_string && !r.pool && !r.local && !r.code) reach_global(r.index);
        for (i32 g : f->local_const_globals) reach_global(g);
        for (CallFix& x : c.calls) reach(x.target = stays(x.target));
        for (Reloc& r : c.asm_calls) {
            if (!r.is_string) reach_global(r.index);
            if (r.func) reach(r.func = stays(r.func));
        }
        for (Function*& g : f->fnptr_table) reach(g = stays(g));
    }
    for (const Ftlx::Slot& s : m.ext.slots)
        if (s.own >= 0 && live[s.global]) live[s.own] = 1;  // (a thread-local has no relocations of its own)
}

#include "ftlx/objects/tls_direct.inc"

void Executable::ftlx_object(const char* path) {
    IR::Module& m = *m_;
    // What can be used from outside, and what that uses.
    Vec<Function*> funcs{m.main};
    Vec<u8> live(m.globals.size(), 0);
    Vec<i32> data;
    for (const auto& [name, k] : m.ext.exports)
        if (Function* f = m.ext.fns[k]; f && !contains(funcs, f)) funcs.push_back(f);
    for (const auto& [name, g] : m.ext.var_exports)
        if (!live[g]) live[g] = 1, data.push_back(g);
    for (i32 g : m.ext.frames)
        if (!live[g]) live[g] = 1, data.push_back(g);
    ftlx_reach(m, funcs, live, data, [](Function* f) { return f; });
    erase_if(m.ext.slots, [&](const Ftlx::Slot& s) { return !live[s.global]; });
    const i32 tcb = s_->img.link.tcb;
    live[tcb] = 1;
    Vec<i32> global_at(m.globals.size(), -1), string_at(m.strings.size(), -1);
    i32 globals = 0;
    Vec<i32> strings;
    for (usize g = 0; g < m.globals.size(); ++g)
        if (live[g]) global_at[g] = globals++;
    auto global = [&](i64 g) { return g < 0 ? i64(-1) : i64(global_at[usize(g)]); };
    auto string = [&](i64 s) {
        if (s < 0) return i64(-1);
        if (string_at[usize(s)] < 0) string_at[usize(s)] = i32(strings.size()), strings.push_back(i32(s));
        return i64(string_at[usize(s)]);
    };
    Ftlx::ObjectOut o;
    Ftlx::ObjectHead head;
    head.version = String(ftlc_public_version) + (opts_.cxx && Ftlx::gnu ? "-gnu" : ""), head.isa = m.isa, head.cxx = opts_.cxx,
    head.system = Ftlx::dyn.system, head.opt_level = Ftlx::dyn.unit_level;
    UnorderedSet<String> seen;
    auto define = [&](const String& name) {
        seen.insert(name);
        head.defines.push_back({name, u8((m.ext.weak.contains(name) ? head.Weak : 0) | (m.ext.hidden.contains(name) ? head.Hidden : 0))});
    };
    for (const auto& [name, k] : m.ext.exports) define(name);
    for (const auto& [name, g] : m.ext.var_exports) define(name);
    for (const Ftlx::Slot& s : m.ext.slots)
        if (!s.symbol.empty() && !s.optional && seen.insert(s.symbol).second) head.needs.push_back(s.symbol);
    head.inside = m.ext.inside;
    head.write(o);
    o.num(u64(global(tcb)));
    UnorderedMap<const Function*, usize> at;
    for (const Function* f : funcs) at.emplace(f, at.size() + 1);
    // (the strings are numbered as they come, and written before the rest)
    Ftlx::ObjectOut names = std::move(o);
    o.s.clear();
    auto fn = [&](const Function* f) {
        auto it = at.find(f);
        o.num(it == at.end() ? 0 : it->second);
    };
    o.num(funcs.size());
    for (Function* f : funcs) {
        FuncCode& c = *static_cast<FuncCode*>(f->code);
        o.text(f->name), o.num(f->align), o.num(u64(f->is_runtime) | u64(c.line_aligned) << 1 | u64(c.never) << 2);
        o.num(u64(f->ret_ty)), o.num(f->params.size());
        for (Ty t : f->params) o.num(u64(t));
        o.num(c.entry), o.num(c.code_hash), o.text({reinterpret_cast<const char*>(c.a.code.data()), c.a.code.size()});
        o.num(c.abs.size());
        for (const SymReloc& r : c.abs) {
            const bool own = r.pool || r.local || r.code;
            o.num(r.at), o.sig(own ? i64(r.index) : r.is_string ? string(r.index) : global(r.index)), o.sig(r.addend);
            o.num(u64(r.is_string) | u64(r.tls) << 1 | u64(r.pool) << 2 | u64(r.local) << 3 | u64(r.code) << 4 | u64(r.rel) << 5 | u64(r.image) << 6);
        }
        o.num(c.calls.size());
        for (const CallFix& x : c.calls) o.num(x.at), fn(x.target), o.num(x.table);
        o.num(c.asm_calls.size());
        for (const Reloc& r : c.asm_calls)
            o.num(r.at), o.num(u64(r.kind)), o.num(r.is_string), o.sig(r.is_string ? string(r.index) : global(r.index)), o.sig(r.addend), fn(r.func);
        o.num(c.pool.size());
        for (const PoolReq& p : c.pool) o.num(p.kind), o.num(p.bits);
        o.num(f->local_const_globals.size());
        for (i32 g : f->local_const_globals) o.num(u64(global(g)));
        o.num(f->fnptr_table.size());
        for (const Function* g : f->fnptr_table) fn(g);
    }
    o.num(u64(globals));
    for (usize k = 0; k < m.globals.size(); ++k) {
        if (!live[k]) continue;
        const Global& g = m.globals[k];
        o.text(g.name), o.num(g.size), o.num(g.align);
        o.num(u64(g.zero) | u64(g.tls) << 1 | u64(g.lazy_guard) << 2 | u64(g.readonly) << 3 | u64(g.tls_direct) << 4);
        o.bytes(g.zero ? Vec<u8>() : g.data);
        o.num(g.relocs.size());
        for (const Global::Reloc& r : g.relocs) o.num(r.offset), o.sig(string(r.string_index)), o.sig(global(r.global_index)), o.sig(r.addend);
    }
    o.num(m.ext.fns.size());
    for (const Function* f : m.ext.fns) fn(f);
    erase_if(m.ext.imports, [&](const auto& x) { return !at.contains(x.first); });
    o.num(m.ext.imports.size());
    for (const auto& [f, name] : m.ext.imports) fn(f), o.text(name);
    o.num(m.ext.slots.size());
    for (const Ftlx::Slot& s : m.ext.slots)
        o.text(s.symbol), o.sig(s.addend), o.num(u64(global(s.global))), o.num(s.offset), o.sig(global(s.own)),
            o.num(u64(s.kind) | u64(s.optional) << 3);
    o.num(m.ext.exports.size());
    for (const auto& [name, k] : m.ext.exports) o.text(name), o.num(k);
    o.num(m.ext.var_exports.size());
    for (const auto& [name, g] : m.ext.var_exports) o.text(name), o.num(u64(global(g)));
    o.num(m.ext.frames.size());
    for (i32 g : m.ext.frames) o.num(u64(global(g)));
    fn(m.main);
    names.num(strings.size());
    for (i32 s : strings) names.text(m.strings[usize(s)]);
    names.s += o.s;
    write_output_file(path, {StringView(names.s)}, false);
}

struct FtlxLink {
    struct Definition {
        isize fn = -1;
        i32 global = -1;
        const String* from = nullptr;
        u8 flags = 0;
    };
    IR::Module& m;
    const i32 program_tcb;
    const String program = "the program's start code";
    UnorderedMap<String, Definition> names;
    Vec<Function*> work = m.funcs, made;
    const usize program_globals = m.globals.size();
    UnorderedMap<const Function*, Function*> same;  // copies of an inline function or template: the first stays
    Vec<Ftlx::Slot> open;                           // names that stay for the loader
    bool failed = false;
    // The file being read: what its numbers begin at.
    i32 tcb = 0, strings = 0, globals = 0;
    usize fns = 0;
    Vec<Function*> fs;

    Function* fn(Ftlx::ObjectIn& in) const {
        u64 k = in.num();
        if (k > fs.size()) in.bad();
        return k ? fs[k - 1] : nullptr;
    }
    i32 place(i64 g) const { return g < 0 ? i32(g) : g == tcb ? program_tcb : i32(g) + globals; }
    Function* stays(Function* f) const {
        for (auto it = same.find(f); it != same.end(); it = same.find(f)) f = it->second;
        return f;
    }
    static bool in_library(const String& name) {
        return any_of(Ftlx::dyn.libs, [&](const Ftlx::Library& l) { return !l.object && l.defines.contains(name); });
    }
    // In a library, a variable that other modules may have too keeps its name: all use the first one loaded.
    bool shared(const Definition& d) const {
        return Ftlx::dyn.shared && d.global >= 0 && !(d.flags & Ftlx::ObjectHead::Hidden)
            && (d.from == &program || (d.flags & Ftlx::ObjectHead::Weak) || !m.globals[d.global].tls);
    }

    void program_names() {
        for (const auto& [name, k] : m.ext.exports) names[name] = {isize(k), -1, &program};
        for (const auto& [name, g] : m.ext.var_exports) names[name] = {-1, g, &program};
        if (Ftlx::dyn.shared) {
            // The start code (link.inc) has functions of its own for what the loader calls by these names.
            for (const char* what : {"std_init", "tls_init", "tls_fini"}) {
                const String own = "_ftlx_link_" + String(what);
                for (auto& [name, k] : m.ext.exports)
                    if (name == "__ftl_x_" + String(what)) k = usize(names[own].fn);
                erase_if(m.ext.exports, [&](const auto& e) { return e.first == own; });
            }
        }
    }
    void read_function(Ftlx::ObjectIn& in, Function* f) {
        FuncCode& c = *new FuncCode;
        f->code = &c;
        f->name = in.text(), f->align = u32(in.num());
        u64 bits = in.num();
        f->is_runtime = bits & 1, c.line_aligned = bits & 2, c.never = bits & 4;
        f->ret_ty = Ty(in.num());
        for (usize k = in.count(); k; --k) f->params.push_back(Ty(in.num()));
        c.entry = in.num(), c.code_hash = in.num();
        StringView code = in.text();
        c.a.code.resize(code.size());
        if (!code.empty()) std::memcpy(c.a.code.data(), code.data(), code.size());
        auto inside = [&](u64 at) {
            if (at + 4 > code.size()) in.bad();
            return u32(at);
        };
        for (usize k = in.count(); k; --k) {
            SymReloc r{};
            r.at = inside(in.num()), r.index = i32(in.sig()), r.addend = in.sig();
            u64 b = in.num();
            r.is_string = b & 1, r.tls = b & 2, r.pool = b & 4, r.local = b & 8, r.code = b & 16, r.rel = b & 32, r.image = b & 64;
            if (!r.pool && !r.local && !r.code) r.index = r.is_string ? r.index + strings : place(r.index);
            c.abs.push_back(r);
        }
        for (usize k = in.count(); k; --k) {
            CallFix x{};
            x.at = inside(in.num()), x.target = fn(in), x.table = in.num() != 0;
            if (!x.target) in.bad();
            c.calls.push_back(x);
        }
        for (usize k = in.count(); k; --k) {
            Reloc r{};
            r.at = inside(in.num()), r.kind = RelocKind(in.num()), r.is_string = in.num() != 0;
            i64 index = in.sig();
            r.index = r.is_string ? i32(index) + strings : place(index);
            r.addend = in.sig(), r.func = fn(in);
            c.asm_calls.push_back(r);
        }
        for (usize k = in.count(); k; --k) {
            auto kind = PoolReq::Kind(in.num());
            c.pool.push_back({kind, in.num()});
        }
        for (usize k = in.count(); k; --k) f->local_const_globals.push_back(place(i64(in.num())));
        for (usize k = in.count(); k; --k) f->fnptr_table.push_back(fn(in));
    }
    void read_global(Ftlx::ObjectIn& in) {
        Global& g = m.globals.emplace_back();
        g.name = in.text(), g.size = u32(in.num()), g.align = u32(in.num());
        u64 b = in.num();
        g.zero = b & 1, g.tls = b & 2, g.lazy_guard = b & 4, g.readonly = b & 8, g.tls_direct = b & 16;
        g.data = in.bytes();
        for (usize k = in.count(); k; --k) {
            Global::Reloc r{};
            r.offset = u32(in.num());
            i64 s = in.sig();
            r.string_index = s < 0 ? -1 : i32(s) + strings;
            r.global_index = place(in.sig()), r.addend = in.sig();
            if (r.string_index < 0 && r.global_index < 0 && r.addend >= 0) r.addend += i64(fns);
            g.relocs.push_back(r);
        }
    }
    // NAME of file N is D. FLAGS: what the file's head says of it.
    void define(StringView name, usize n, Definition d) {
        auto [it, fresh] = names.try_emplace(Ftlx::object_own_name(name, n), d);
        if (fresh) return;
        Definition& was = it->second;
        if (!(was.flags & Ftlx::ObjectHead::Weak) && !(d.flags & Ftlx::ObjectHead::Weak)) {
            std::fprintf(stderr, "ftlc: error: '%s' is defined in both %s and %s\n", String(name).c_str(), was.from->c_str(), d.from->c_str());
            failed = true;
        }
        // (attribute weak: another file's definition without it is preferred)
        if ((was.flags & Ftlx::ObjectHead::Weak) && !(d.flags & Ftlx::ObjectHead::Weak)) std::swap(was, d);
        if (d.fn >= 0 && was.fn >= 0) {
            Function *&old = m.ext.fns[usize(d.fn)], *stays = m.ext.fns[usize(was.fn)];
            if (old && stays && old != stays) same[old] = stays, old = stays;
        }
    }
    void read(usize n) {
        const Ftlx::Object& ob = Ftlx::dyn.objects[n];
        Ftlx::ObjectIn in(ob);
        Ftlx::ObjectHead head;
        head.read(in);
        m.isa |= head.isa;
        tcb = i32(in.num());
        strings = i32(m.strings.size()), globals = i32(m.globals.size()), fns = m.ext.fns.size();
        for (usize c = in.count(); c; --c) m.strings.emplace_back(in.text());
        fs.assign(in.count(), nullptr);
        for (Function*& f : fs) made.push_back(f = arena().make<Function>());
        for (Function* f : fs) read_function(in, f);
        for (usize c = in.count(); c; --c) read_global(in);
        for (usize c = in.count(); c; --c) m.ext.fns.push_back(fn(in));
        for (usize c = in.count(); c; --c) {
            Function* f = fn(in);
            if (!f) in.bad();
            m.ext.imports.push_back({f, String(in.text())});
        }
        for (usize c = in.count(); c; --c) {
            Ftlx::Slot s;
            s.symbol = in.text(), s.addend = in.sig(), s.global = place(i64(in.num())), s.offset = u32(in.num());
            s.own = place(in.sig());
            u64 kind = in.num();
            s.kind = Ftlx::Slot::Kind(kind & 7), s.optional = kind & 8;
            m.ext.slots.push_back(std::move(s));
        }
        usize named = 0;
        auto define = [&](StringView name, Definition d) {
            d.from = &ob.path;
            if (named < head.defines.size()) d.flags = head.defines[named++].flags;
            this->define(name, n, d);
        };
        for (usize c = in.count(); c; --c) {
            StringView name = in.text();
            define(name, {isize(in.num() + fns)});
        }
        for (usize c = in.count(); c; --c) {
            StringView name = in.text();
            define(name, {-1, place(i64(in.num()))});
        }
        for (usize c = in.count(); c; --c) m.ext.frames.push_back(place(i64(in.num())));
        define("_ftlx_init", {isize(m.ext.fns.size())});
        m.ext.fns.push_back(fn(in));
    }
    // One function for each name.
    void join_functions() {
        // A call of another file's function names a small one that jumps there: from here on the function itself.
        // (With other parameters than the definition's it stays: C allows such declarations, and the jump is what they get elsewhere.)
        // (It stays with frames too: it is what an exception of the other file is caught by, ftlx/stdcxx/gnu_throw.cpp.)
        for (const auto& [f, name] : m.ext.imports)
            if (auto it = names.find(name); m.ext.frames.empty() && it != names.end() && it->second.fn >= 0)
                if (Function* g = m.ext.fns[usize(it->second.fn)]; g && g != f && g->ret_ty == f->ret_ty && g->params == f->params) same[f] = g;
        for (Function*& f : m.ext.fns)
            if (f) f = stays(f);
    }
    // Every name the object files or the program define is settled here; the others stay for the loader.
    void settle() {
        for (Ftlx::Slot& s : m.ext.slots) {
            auto it = s.symbol.empty() ? names.end() : names.find(s.symbol);
            if (it != names.end() && shared(it->second)) it = names.end();
            if (it != names.end() && s.kind == Ftlx::Slot::Address) {
                for (Global::Reloc& r : m.globals[s.global].relocs)
                    if (r.offset == s.offset && r.string_index < 0 && r.global_index < 0 && r.addend == -1) {
                        if (it->second.fn >= 0) r.addend = it->second.fn;
                        else r.global_index = it->second.global, r.addend = s.addend;
                        break;
                    }
                continue;
            }
            if (it != names.end()) s.own = it->second.global, s.symbol.clear();
            else if (s.optional && s.kind == Ftlx::Slot::Address && !Ftlx::dyn.shared && !in_library(s.symbol)) {  // (stays null)
                erase_if(m.globals[s.global].relocs, [&](const Global::Reloc& r) { return r.offset == s.offset; });
                continue;
            }
            open.push_back(std::move(s));
        }
        if (!Ftlx::dyn.shared) ftlx_tls_direct(m, made, open);
    }
    // What a library needs of the program or has its own version of, or all of it (-rdynamic, -shared), is offered to the loader.
    void offer() {
        UnorderedSet<StringView> asked;
        for (const Ftlx::Library& l : Ftlx::dyn.libs)
            if (!l.object) asked.insert(l.needs.begin(), l.needs.end());
        const bool all = Ftlx::dyn.shared || Ftlx::dyn.export_all;
        for (const auto& [name, d] : names) {
            if (d.from == &program || !(all ? !(d.flags & Ftlx::ObjectHead::Hidden) : asked.contains(name) || in_library(name))) continue;
            if (d.fn >= 0) m.ext.exports.push_back({name, usize(d.fn)});
            else m.ext.var_exports.push_back({name, d.global});
        }
        sort(m.ext.exports), sort(m.ext.var_exports);
    }
    // Only what the program reaches is written.
    void keep_reached() {
        Vec<u8> live(m.globals.size(), 0);
        Vec<i32> data;
        auto root = [&](i32 g) {
            if (!live[g]) live[g] = 1, data.push_back(g);
        };
        for (i32 g = 0; g < i32(program_globals); ++g) root(g);
        for (const auto& [name, g] : m.ext.var_exports) root(g);
        for (i32 g : m.ext.frames) root(g);
        UnorderedSet<const Function*> own(work.begin(), work.end());
        for (const auto& [name, k] : m.ext.exports)
            if (Function* f = m.ext.fns[k]; f && own.insert(f).second) work.push_back(f);
        ftlx_reach(m, work, live, data, [&](Function* f) { return stays(f); });
        m.funcs = std::move(work);
        erase_if(open, [&](const Ftlx::Slot& s) { return !live[s.global]; });
        Vec<String> missing;
        for (const Ftlx::Slot& s : open) {
            if (s.symbol.empty() || s.optional || Ftlx::dyn.shared || contains(missing, s.symbol)
                || in_library(s.symbol))
                continue;
            missing.push_back(s.symbol);
        }
        m.ext.slots = std::move(open);
        for (const String& n : missing) std::fprintf(stderr, "ftlc: error: undefined reference to '%s'\n", n.c_str());
        if (!missing.empty()) std::exit(1);
    }
};

// Adds the object files to the finished program: numbers in them move by what is there already, names are looked up.
void Executable::ftlx_link() {
    if (Ftlx::dyn.objects.empty()) return;
    FtlxLink l{*m_, s_->img.link.tcb};
    l.program_names();
    for (usize n = 0; n < Ftlx::dyn.objects.size(); ++n) l.read(n);
    if (l.failed) std::exit(1);
    l.join_functions(), l.settle(), l.offer(), l.keep_reached();
}
