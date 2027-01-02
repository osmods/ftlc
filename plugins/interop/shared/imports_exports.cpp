#pragma once
// What a module imports and exports.
#include "version.h"

namespace Ftl {
namespace {

// Names a program with export_all offers to libraries: the functions of the C runtime.
constexpr const char* public_names[] = {
#include "interop/shared/public_names.inc"
};

String library_symbol(StringView name) {
    if (name == "__ftl_exit") return "exit";
    // What rt/glibc.c has a version of for other compilers' code (__ftl_x_c_NAME, offered as NAME): the runtime's own
    // is offered under another name.
    static const UnorderedSet<String> two = [] {
        UnorderedSet<String> r;
        for (StringView n : public_names)
            if (n.starts_with("__ftl_x_c_")) r.insert(String(n.substr(10)));
        return r;
    }();
    String s(name);
    if (two.contains(s) || name.starts_with("__ftl_")) s += "@", s += ftlc_public_version;
    return s;
}

// FTLC drops the attribute visibility: notes the names declared with it, before the attributes are taken out. In C++
// those at file scope and in namespaces, with the names' scope; members of classes are not read.
// (#pragma GCC visibility is not read.)
void PluginParser::visibility(const LexResult& lx, usize from, bool cxx) {
    find_assigned();
    if (!Ftlx::dyn.shared) return;
    const Vec<Token>& t = lx.tokens;
    static const u32 sym_attr = interner().intern("__attribute__"), sym_attr2 = interner().intern("__attribute");
    auto is_attr = [&](usize k) { return t[k].kind == Tok::Ident && (t[k].sym == sym_attr || t[k].sym == sym_attr2); };
    auto ends = [&](usize k) {
        Tok d = t[k].kind;
        return d == Tok::Semi || d == Tok::LBrace || d == Tok::RBrace || d == Tok::Assign || d == Tok::Eof;
    };
    auto past = [&](usize k) {
        for (int d = 0; t[k].kind != Tok::Eof; ++k)
            if (d += nesting(t[k].kind); d <= 0) return k + 1;
        return k;
    };
    struct Scope {
        bool named;
        String prefix;
    };
    Vec<Scope> scopes;
    // What the '{' at i begins: a namespace, extern "C", or a place whose names are not read.
    auto opened = [&](usize i) -> Scope {
        const String prefix = scopes.empty() ? String() : scopes.back().prefix;
        if ((!scopes.empty() && !scopes.back().named) || i < from + 2) return {false, ""};
        if (t[i - 1].kind == Tok::StrLit && t[i - 2].kind == Tok::KwExtern) return {true, prefix};
        usize k = i;
        while (k > from && !ends(k - 1) && t[k - 1].kind != Tok::KwNamespace) --k;
        if (k == from || t[k - 1].kind != Tok::KwNamespace) return {false, ""};
        String name;
        for (; k < i; ++k) {
            if (is_attr(k)) k = past(k + 1) - 1;
            else if (t[k].kind == Tok::LBrack) k = past(k) - 1;
            else if (t[k].kind == Tok::Ident) name += interner().name(t[k].sym), name += "::";
        }
        return {!name.empty(), prefix + name};
    };
    for (usize i = from; i + 2 < t.size(); ++i) {
        if (cxx && t[i].kind == Tok::LBrace) scopes.push_back(opened(i));
        if (cxx && t[i].kind == Tok::RBrace && !scopes.empty()) scopes.pop_back();
        if (t[i].kind != Tok::Ident || t[i + 1].kind != Tok::LParen || t[i + 2].kind != Tok::StrLit) continue;
        StringView word = interner().name(t[i].sym);
        if ((word != "visibility" && word != "__visibility__") || (!scopes.empty() && !scopes.back().named)) continue;
        StringView how = lx.strings[t[i + 2].str];
        // The declaration's name: what stands before its first parameter list, or last.
        usize k = i;
        while (k > from && !ends(k - 1)) --k;
        u32 name = 0;
        while (!ends(k)) {
            bool attr = is_attr(k) || (t[k].kind == Tok::LBrack && t[k + 1].kind == Tok::LBrack);
            if (attr) k = past(is_attr(k) ? k + 1 : k);
            else if (t[k].kind == Tok::LParen && name) break;
            else if (t[k].kind == Tok::LParen || t[k].kind == Tok::LBrack) k = past(k);
            else name = t[k].kind == Tok::Ident ? t[k].sym : name, ++k;
        }
        if (name && !scopes.empty() && !scopes.back().prefix.empty())
            name = interner().intern(scopes.back().prefix + String(interner().name(name)));
        if (name && how == "import") Ftlx::dyn.imported.insert(String(interner().name(name)));  // (shared/declspec.cpp)
        else if (name) Ftlx::dyn.hidden_names[name] = how == "hidden" || how == "internal";
    }
}

void PluginParser::unit_name(const String& name, bool weak, bool hidden) {
    if (weak) ext().weak.insert(name);
    if (hidden) ext().hidden.insert(name);
}

// The program's own definition of a function of the C library.
bool PluginParser::own_version(const Func* f) const {
    return f->c_runtime && f->user_def && f->body && !f->cls && !f->is_static && !ext().imports.contains(f)
        && !contains(ext().kept_, f) && !interner().name(f->name).starts_with("__ftl");
}

// A function a C program can name from another module.
bool PluginParser::c_named(const Func* f) const {
    if (own_version(f)) return true;
    StringView n = interner().name(f->name);
    return !f->runtime && !f->cls && !f->ns && !f->link && !f->is_static && !(f->attrs & FnAttr::Internal)
        && (unit_langs_ ? f->c_linkage != 0 : f->extern_c || !cxx()) && !f->dispatcher && !f->fp_thunk && !f->implicit
        && !n.starts_with("__ftl") && n.find_first_of(".<") == StringView::npos && n != "main";
}

// What a C function is called in other modules: int __sigsetjmp_cancel(...) __asm__("__sigsetjmp") (glibc's headers).
String PluginParser::symbol_of(const Func* f) const {
    const auto label = lx_.asm_labels.find(u64{f->name} << 32 | f->loc.line);
    if (label == lx_.asm_labels.end()) return String(interner().name(f->name));
    const StringView n = interner().name(label->second);
    return String(Ftlx::apple && n.starts_with('_') ? n.substr(1) : n);  // (a C name has a _ more there)
}

static bool can_change(const Var* v) {
    if (!v) return Ftlx::dyn.none;  // (a system call)
    return v->global && !v->is_const && !v->ro_image && !(v->cv & Var::obj_const);
}

// Collects the functions called and the variables named in a body.
static void gather_uses(const Stmt* s, Vec<const Func*>& calls, Vec<const Var*>& vars);
static void gather_uses(const Expr* e, Vec<const Func*>& calls, Vec<const Var*>& vars) {
    if (!e) return;
    if ((e->kind == ExprKind::Call || e->kind == ExprKind::FuncRef) && e->fn) calls.push_back(e->fn);
    if (e->kind == ExprKind::Var && e->var && e->var->global) vars.push_back(e->var);
    if (e->kind == ExprKind::Syscall && !e->ival) vars.push_back(nullptr);
    for (const Expr* c : {e->a, e->b, e->third()}) gather_uses(c, calls, vars);
    for (const Expr* c : e->cargs()) gather_uses(c, calls, vars);
    gather_uses(e->body_stmt(), calls, vars);
}
static void gather_uses(const Stmt* s, Vec<const Func*>& calls, Vec<const Var*>& vars) {
    if (!s) return;
    for (const Expr* e : {static_cast<const Expr*>(s->expr), static_cast<const Expr*>(s->step_expr())})
        gather_uses(e, calls, vars);
    for (const Stmt* c : {static_cast<const Stmt*>(s->init), static_cast<const Stmt*>(s->body),
             static_cast<const Stmt*>(s->else_stmt())})
        gather_uses(c, calls, vars);
    for (const Stmt* c : s->clist()) gather_uses(c, calls, vars);
}

// Whether one of the libraries defines it.
bool PluginParser::offers(StringView n) {
    if (ext().offered_.empty())
        for (const Ftlx::Library& l : Ftlx::dyn.libs)
            for (const auto& [name, version] : l.defines) ext().offered_.insert(name);
    return ext().offered_.contains(String(n));
}

// Whether a function that is declared and not defined here may be another module's, although the C library has one of
// its name: a linked library's, or in a library and a .o file whoever's is found. (Memory stays the runtime's: what
// malloc hands out, free takes back.)
bool PluginParser::not_c_library(const Func* f, StringView n) {
    if (Ftlx::dyn.system) return !builtin_in_c(n) && !Ftlx::dyn.owns(n);
    return !Ftlx::dyn.none && (is_replaced(n) || (Ftlx::dyn.shared && !Ftlx::is_memory(n)));
}
bool PluginParser::is_replaced(StringView n) {
    return !Ftlx::is_memory(n) && any_of(Ftlx::dyn.libs, [&](const Ftlx::Library& l) {
        return !l.of_the_system && l.defines.contains(String(n));
    });
}

// A linked library's function takes the place of the C library's that the program calls, as if the program defined it.
// Only if the program itself refers to it: other names may be the same by chance.
bool PluginParser::replace_runtime() {
    Vec<Func*> replaced;
    for (Func* f : prog_.funcs)
        if (f->c_runtime && !f->user_def && !f->cls && (f->body || f->lazy) && !ext().imports.contains(f)
            && is_replaced(interner().name(f->name)))
            replaced.push_back(f);
    if (replaced.empty()) return false;
    Vec<const Func*> calls;
    Vec<const Var*> vars;
    for (const Func* f : prog_.funcs)
        if (!f->runtime && f->body) gather_uses(f->body, calls, vars);
    UnorderedSet<const Func*> called;
    for (const Func* c : calls) {
        while (c->link) c = c->link;
        called.insert(c);
    }
    bool changed = false;
    for (Func* f : replaced)
        if (f->ty->variadic) {
            // (each call goes through the address: call_outside)
            if (func_ids_.contains(f)) import_address(f, String(interner().name(f->name))), changed = true;
        } else if (called.contains(f) || func_ids_.contains(f))
            import_function(f, String(interner().name(f->name))), f->user_def = changed = true;
    return changed;
}

// Only f's address is the symbol's.
void PluginParser::import_address(Func* f, String symbol) {
    ext().imports.emplace(f, std::move(symbol));
    if (usize k = fn_id(f); k < ext().fns.size()) ext().fns[k] = f;  // (it may have got an entry before)
}

// f's body becomes a call of the symbol's address.
// ARM64: other compilers' long double has 128 bits, FTLC's the precision of double. One that is passed or returned is
// converted; for one in memory that both sides see nobody could do it. (x86-64: both have x87's.)
// Whether a 't' in memory has one, or leads to one.
bool PluginParser::long_double_in(const Type* t) {
    Vec<const StructDef*> seen;
    auto in = [&](auto& self, const Type* x) -> bool {
        if (!x) return false;
        if (x->is_float()) return x->size == 16;
        auto called = [&](const Type* fn) {
            auto shared = [&](const Type* p) { return p && !p->is_float() && self(self, p); };
            return shared(fn->base) || any_of(fn->params, shared);
        };
        if (x->kind == TypeKind::Ptr || x->kind == TypeKind::Ref || x->kind == TypeKind::Array)
            return x->base && (x->base->kind == TypeKind::Func ? called(x->base) : self(self, x->base));
        if (!x->is_struct() || !x->sd || !x->sd->complete || ext().no_long_double_.contains(x->sd)
            || contains(seen, x->sd))
            return false;
        seen.push_back(x->sd);
        if (any_of(x->sd->bases, [&](const BaseSpec& b) { return self(self, b.ty); })
            || any_of(x->sd->fields, [&](const Field& m) { return self(self, m.ty); }))
            return true;
        if (x->sd->ns == Plugin::library.std_ns) return false;  // (its virtual functions are its own matter)
        for (const Func* f : x->sd->methods)
            if (f->is_virtual && called(f->ty)) return true;
        return false;
    };
    if (!Ftlx::arm64) return false;
    if (in(in, t)) return true;
    ext().no_long_double_.insert(seen.begin(), seen.end());
    return false;
}
bool PluginParser::shares_long_double(const Type* fn) {
    auto shared = [&](const Type* t) { return t && !t->is_float() && long_double_in(t); };
    return Ftlx::arm64 && (shared(fn->base) || any_of(fn->params, shared));
}
// cin >> x calls std::num_get's virtual do_get(..., long double&): for an f like that the one for double, as FTLC's
// long double is in memory. All others are themselves.
Func* PluginParser::reads_double(Func* f) {
    auto last = [&](const Func* g, u32 size) {
        const Type* t = g->name != f->name || g->ty->params.empty() ? nullptr : g->ty->params.back();
        return t && t->kind == TypeKind::Ref && t->base->is_float() && t->base->size == size;
    };
    if (f->cls->sd->ns == Plugin::library.std_ns && last(f, 16))
        for (Func* g : f->cls->sd->methods)
            if (g->is_virtual && last(g, 8)) return g;
    return f;
}
// d calls 'target', a function of type 'fn' that only the run knows. If they share a long double, it has to be one of
// this file: the program stops if it isn't.
void PluginParser::check_long_double(Func* d, const Type* fn, Expr* target) {
    if (!Ftlx::arm64 || Ftlx::dyn.none || !shares_long_double(fn)) return;
    SrcLoc loc{};
    Override in_d(fn_, d);
    Func* check = rt_func(Ftlx::dyn.system ? "__ftl_x_s_same_long_double" : "__ftl_x_same_long_double");
    d->body = block_of({expr_stmt(call(check, {cast(target, ptr(void_type))}, loc), loc), d->body}, loc);
}
void PluginParser::refuse_long_double(SrcLoc loc, StringView name) {
    fatal(loc,
        "'{}' shares a long double in memory with other files: on arm64 other compilers' has 128 bits, FTLC's has "
        "double's 64. Only one that is passed or returned by value is converted (static or hidden: not shared)",
        name);
}

void PluginParser::import_function(Func* f, String symbol) {
    if (shares_long_double(f->ty)) {
        // What g++'s library has to read one (cin >> x): in its place the same for a double, as FTLC's is in memory.
        bool known = false;
        for (const char* name :
            {"_ZSt14__convert_to_vIeE", "_ZNSirsERe", "_ZNSt13basic_istreamIwSt11char_traitsIwEErsERe",
                "_ZNSi10_M_extractIeE", "_ZNSt13basic_istreamIwSt11char_traitsIwEE10_M_extractIeE"})
            if (symbol.starts_with(name)) symbol[StringView(name).rfind('e')] = 'd', known = true;
        if (!known) refuse_long_double(f->loc, interner().name(f->name));
    }
    if (!ext().imports.emplace(f, std::move(symbol)).second) return;
    usize k = fn_id(f);
    if (k < ext().fns.size()) ext().fns[k] = f;  // (it may have got an entry before it was known to be an import)
    usize n = f->ty->params.size();
    bool sret = f->ty->base->is_aggregate();
    if (f->params.size() != n) {
        f->params.clear();
        for (usize i = 0; i < n; ++i) f->params.push_back(new_var(i == 0 && sret ? sym_ret_ : 0, f->ty->params[i]));
    }
    f->locals = f->params;
    f->lazy = nullptr;
    Expr* target = fn_word(f);
    ext().quiet_ = Ftlx::class_tables && (f->is_noexcept || !can_raise(f));
    if (needs_marshalling(f->ty, 0)) ext().marshalled.insert(f), marshal_call(f, f->ty, sret, n, target);
    else direct_call(f, f->ty, 0, n, target);
    ext().quiet_ = false;
}

// The C runtime functions that depend on the runtime's state; direct: those that touch it themselves.
UnorderedSet<const Func*> PluginParser::stateful_functions(UnorderedSet<const Func*>* direct) const {
    struct Node {
        Func* f;
        bool state = false;
        Vec<const Func*> calls;
    };
    Vec<Node> nodes;
    UnorderedSet<const Func*> out;
    UnorderedMap<const Func*, usize> at;
    Vec<const Var*> vars;
    for (Func* f : prog_.funcs) {
        if (!f->c_runtime || !f->body || ext().imports.contains(f) || contains(ext().kept_, f) || own_version(f))
            continue;
        at[f] = nodes.size();
        Node& n = nodes.emplace_back(Node{f});
        vars.clear();
        gather_uses(f->body, n.calls, vars);
        n.state = any_of(vars, [](const Var* v) { return can_change(v); });
        if (n.state && direct) direct->insert(f);
    }
    for (bool again = true; again;) {
        again = false;
        for (Node& n : nodes)
            for (const Func* c : n.calls) {
                if (n.state) break;
                while (c->link) c = c->link;
                auto it = at.find(c);
                if (it != at.end() ? nodes[it->second].state : ext().imports.contains(c)) n.state = again = true;
            }
    }
    for (const Node& n : nodes)
        if (n.state) out.insert(n.f);
    return out;
}

// In a shared library: every such function comes from the executable. Of the runtime's internal ones only those that
// touch the state themselves: a C program has none of those that serve C++ (sorting strings, a map's nodes), and the
// library's own copy does the same.
bool PluginParser::import_runtime() {
    UnorderedSet<const Func*> direct, stateful = stateful_functions(&direct);
    bool changed = false;
    for (usize i = 0; i < prog_.funcs.size(); ++i)
        if (Func* f = prog_.funcs[i]; stateful.contains(f) && !f->ty->variadic
            && (direct.contains(f) || !interner().name(f->name).starts_with("__ftl_")))
            import_function(f, library_symbol(interner().name(f->name))), changed = true;
    return changed;
}

void PluginParser::dynamic_start() {
    SrcLoc loc{};
    auto body_of = [&](Func* f, Expr* result) {
        Stmt* r = mk_stmt(StmtKind::Return, loc);
        r->expr = result;
        f->body = block_of({r}, loc);
        f->lazy = nullptr;
        ext().kept_.push_back(f);
    };
    auto params_of = [&](Func* f) {
        f->params.clear();
        for (Type* t : f->ty->params) f->params.push_back(new_var(0, t));
        f->locals = f->params;
    };
    const bool system = Ftlx::dyn.system;
    // (macOS: a thread-local's descriptor begins with the function that finds it. ldr x16, [x0]; br x16)
    ext().tls_get_addr = Ftlx::apple
        ? naked("__ftlx_tls", ptr(void_type), {ptr(void_type)}, {0xF9400010u, 0xD61F0200u}, true)
        : rt_func(Ftlx::windows ? "__ftl_x_thread_local" : system ? "__ftl_x_g___tls_get_addr" : "__tls_get_addr");
    rt_func("__ftl_thread_create");  // any module may start threads: keeps the runtime's locks
    if (Ftlx::dyn.shared || system) {
        Func* main = nullptr;
        for (Func* f : prog_.funcs)
            if (!f->runtime && f->body && interner().name(f->name) == "main") main = f;
        if (Ftlx::dyn.shared) {
            if (main && !Ftlx::dyn.unit) fatal(main->loc, "-shared: a shared library cannot define 'main'");
            if (main) {  // (a .o file: the link's own main calls it)
                main->name = interner().intern("_ftlx_main");
                if (main->ty->base->kind == TypeKind::Int) {  // (main may end without a return)
                    Stmt* r = mk_stmt(StmtKind::Return, loc);
                    r->expr = int_lit(0, int_type, loc);
                    main->body = block_of({main->body, r}, loc);
                }
                main->strict_noexcept = true;  // (an exception that nobody catches ends here)
                ext().exported_.insert(main);
                unit_name("_ftlx_main", false, true);
                ext().exports.push_back({"_ftlx_main", fn_id(main)});
            }
            // The library's constructors hang on this function; the loader calls it.
            Func* start = internal_func(interner().intern("main"), int_type, {});
            body_of(start, int_lit(0, int_type, loc));
            if (Ftlx::windows && !Ftlx::dyn.unit) dll_main(start);
            if (Ftlx::windows && Ftlx::dyn.unit) {
                ext().exports.push_back({"__ftl_x_unit_enter", fn_id(rt_func("__ftl_x_unit_enter"))});
                ext().exports.push_back({"__ftl_x_unit_start", fn_id(start)});
            }
        }
        Func* reg = rt(HookId::rt_statics_register);
        params_of(reg);
        reg->lazy = nullptr;
        ext().kept_.push_back(reg);
        {
            Override in_reg(fn_, reg);
            reg->body = block_of({expr_stmt(call(rt_func("atexit"), {var_ref(reg->params[1], loc)}, loc), loc)}, loc);
        }
        Func* after = rt(HookId::rt_run_atexit_after);
        params_of(after);
        body_of(after, int_lit(0, int_type, loc));
        if (!system && (prog_.cxx || unit_langs_))
            for (HookId h : {HookId::rt_tls_init, HookId::rt_tls_fini}) {
                Func* f = rt(h);
                ext().kept_.push_back(f);
                ext().exports.push_back({h == HookId::rt_tls_init ? "__ftl_x_tls_init" : "__ftl_x_tls_fini", fn_id(f)});
            }
        if (Ftlx::class_tables && (!system || Ftlx::dyn.unit) && (prog_.cxx || unit_langs_))
            ext().exports.push_back({"__ftl_x_std_init", fn_id(init_std())});
        if (!system) return;
    }
    if (Ftlx::windows) body_of(runtime_func("__ftl_host_slots"), call(rt_func("__ftl_x_slots"), {}, loc));
    if (Ftlx::windows) return;  // (its loader has done everything, and FTLC's dlopen asks it)
    if (x87_long_double) ld_used_ = true;  // libraries may print long doubles
    {
        Override in_init(fn_, global_init_func());
        usize at = global_init_->body->list().size();
        if (Ftlx::class_tables && !system)
            global_init_->body->list().push_back(
                expr_stmt(call(rt_func("__ftl_x_std_first"), {func_address(init_std(), loc)}, loc), loc));
        global_init_->body->list().push_back(
            expr_stmt(call(rt_func(system ? "__ftl_x_s_start" : "__ftl_x_start"), {}, loc), loc));
        if (Ftlx::dyn.own_memory)
            global_init_->body->list().push_back(expr_stmt(call(rt_func("__ftl_x_o_start"), {}, loc), loc));
        init_prio_code_.push_back({0, at, global_init_->body->list().size()});
    }
    if (Ftlx::dyn.own_memory) use_own_memory();
    if (system) return;
    tls_descriptor();
    for (const char* name : {"dlopen", "dlsym", "dlclose", "dlerror", "dladdr"}) {
        Func* f = runtime_func(name);
        if (!f || f->user_def) continue;
        Func* to = rt_func("__ftl_x_" + String(name));
        params_of(f);
        Override in_f(fn_, f);
        Vec<Expr*> args;
        for (Var* p : f->params) args.push_back(var_ref(p, loc));
        body_of(f, call(to, std::move(args), loc));
    }
}

// A library's function-local statics are destroyed in one order with the program's: each registers a handler of its own
// when it is ready. (The handler registered at load destroys the rest, the objects of namespace scope.)
bool PluginParser::order_statics() {
    if (!(Ftlx::dyn.shared || Ftlx::dyn.system) || ext().pop_ || !statics_main_) return false;
    Func* release = runtime_func("__ftl_guard_release");
    if (!release || !release->body) return false;
    SrcLoc loc{};
    ext().pop_ = internal_func(interner().intern("__ftlx_pop_static"), void_type, {});
    Override in_pop(fn_, ext().pop_);
    // k = the number of the handler's own object; if (an object has number k) destroy it;
    Var* k = new_temp(long_type, loc);
    Vec<Stmt*> list{expr_stmt(assign(var_ref(k, loc), call(rt_func("__ftl_x_pop_static"), {}, loc)), loc)};
    for (const StaticObj& so : static_objs_) {
        if (so.obj->tls) continue;
        Stmt* s = mk_stmt(StmtKind::If, loc);
        s->expr = bin(ExprKind::Eq, int_type, var_ref(so.seq, loc), var_ref(k, loc));
        s->body = block_of({expr_stmt(assign(var_ref(so.seq, loc), int_lit(INT64_MAX, long_type, loc)), loc),
                            destroy_var(so.obj), mk_stmt(StmtKind::Return, loc)}, loc);
        list.push_back(s);
    }
    ext().pop_->body = mk_stmt(StmtKind::Block, loc);
    ext().pop_->body->list() = std::move(list);
    if (Ftlx::dyn.system && !Ftlx::dyn.shared) main_tls();
    Override in_release(fn_, release);
    release->body = block_of(
        {release->body, expr_stmt(call(rt_func("__ftl_x_push_static"), {var_ref(release->params[0], loc)}, loc), loc),
            expr_stmt(call(rt_func("atexit"), {func_address(ext().pop_, loc)}, loc), loc)},
        loc);
    return true;
}

bool PluginParser::dynamic() {
    if (!Ftlx::dynamic_image || prog_.roots.empty()) return false;
    Ftlx::ProgramExt& x = ext();
    bool changed = !ext().dynamic_started_;
    if (!ext().dynamic_started_) {
        ext().dynamic_started_ = true;
        offers("");
        if (Ftlx::dyn.system) own_check();
        dynamic_start();
        for (const Ftlx::Library& l : Ftlx::dyn.libs)
            for (const String& s : l.needs) {
                if (Ftlx::dyn.system && s.contains('@') && library_symbol(s.substr(0, s.find('@'))) == s)
                    fatal(SrcLoc{}, "'{}' was made for FTLC's own C library: build it with --libc=system too", l.path);
                ext().wanted_.insert(s);
            }
        if (Ftlx::dyn.export_all && !Ftlx::dyn.shared && !Ftlx::dyn.system)
            for (StringView n : public_names)
                ext().wanted_.insert(n.starts_with("__ftl_x_c_") ? String(n.substr(10)) : library_symbol(n));
        if (Ftlx::class_tables && (prog_.cxx || unit_langs_)) init_exceptions();
        Vec<String> names;
        for (const String& s : ext().wanted_)
            if (!s.contains('(')) names.push_back(s);  // (the others are C++ functions)
        sort(names);
        if (Ftlx::dyn.system) names.clear();  // (the system's libraries find each other)
        for (const String& name : names) {
            String n = name.substr(0, name.find('@'));
            if (n != name && library_symbol(n) != name) continue;
            if (n == name && is_replaced(n)) continue;
            if (any_of(
                    prog_.funcs, [&](const Func* f) { return f->body && interner().name(f->name) == n && c_named(f); }))
                continue;
            Func* f = n == name ? find_runtime("__ftl_x_c_" + n) : nullptr;
            if (!f) f = find_runtime(n);
            // (the runtime declares a few that it has for x86-64 only)
            if (f && f->c_runtime && !f->body && !f->lazy) continue;
            if (f && shares_long_double(f->ty)) continue;  // (modfl)
            if (f && f->c_runtime) {
                use(f);
                x.exports.push_back({name, fn_id(f)});
                continue;
            }
            u32 sym = interner().intern(n);
            need_decl(sym);
            if (const Entry* e = lookup(sym);
                e && e->kind == EntryKind::Var && ext().rt_vars_.contains(static_cast<Var*>(e->p))) {
                static_cast<Var*>(e->p)->referenced = true;
                x.var_exports.push_back({name, static_cast<Var*>(e->p)});
            }
        }
    }
    if (!Ftlx::dyn.libs.empty() && !Ftlx::dyn.system && !Ftlx::dyn.shared) changed |= replace_runtime();
    // (.obj files start at the function with Windows' convention: also if FTLC has put its own around the start)
    if (Ftlx::dyn.left_open() && statics_main_)
        for (auto& [name, k] : x.exports)
            if (name == "__ftl_x_unit_start" && k != fn_id(statics_main_)) k = fn_id(statics_main_), changed = true;
    // What a library refers to, or has its own version of, must come from the program if the program defines it.
    auto asked = [&](const String& n) {
        return ext().wanted_.contains(n) || (Ftlx::dyn.system && ext().offered_.contains(n));
    };
    // A C and a C++ file declare one function, each with its own types: a call in either asks for it.
    if (unit_langs_)
        for (const Func* f : prog_.funcs)
            if (f->link && f->referenced && !f->body) {
                Func* to = f->link;
                while (to->link) to = to->link;
                to->referenced = true;
            }
    for (usize i = 0; i < prog_.funcs.size(); ++i) {
        Func* f = prog_.funcs[i];
        if (x.imports.contains(f) || ext().exported_.contains(f)) continue;
        if (!f->body && (f->lazy || !f->referenced)) continue;  // (nobody has asked for it yet; its name takes time)
        if (ext().wrapped_.contains(f)) continue;
        String n(interner().name(f->name));
        if (Ftlx::dyn.system && !f->body && has_wrapper(n) && c_named(f) && !Ftlx::dyn.owns(n)) {
            forward_to(f, rt_func("__ftl_x_s_" + n));
            ext().wrapped_.insert(f);  // (not exported: what other modules call is the system's)
            changed = true;
            continue;
        }
        // (glibc's <wchar.h> has C++ overloads with the C function's name: wchar_t* wcschr(...) __asm__("wcschr"))
        if (!f->body && lx_.asm_labels.contains(u64{f->name} << 32 | f->loc.line)) n = symbol_of(f);
        else if (!c_named(f)) {
            other_form(f);
            n = Ftlx::class_tables && (!f->body || !everywhere(f) || for_others(f)) ? cxx_name(f) : String();
            if (n.empty()) continue;
        }
        const bool c_inline = f->declared_inline && c_named(f);
        // Only for calls in this file, like glibc's at -O2.
        if (c_inline && f->body && (cxx() ? (f->attrs & FnAttr::GnuInline) != 0 : gnu_inline_only_.contains(f)))
            continue;
        // (Microsoft's headers: each file keeps what it uses. Exported, they would all be there, and ask for more functions.)
        if (Ftlx::dyn.left_open() && c_inline && f->body && diag_line_in_system_header(f->loc.line)) continue;
        if (f->body) {
            const String twin = c_named(f) ? String() : gnu_twin(f);
            if (!Ftlx::dyn.shared && !Ftlx::dyn.export_all && !asked(n) && (twin.empty() || !asked(twin))) continue;
            ext().exported_.insert(f);
            if (shares_long_double(f->ty)) {
                if (c_inline || for_others(f) || Ftlx::dyn.hidden(f->name)) continue;  // (each file keeps its own)
                refuse_long_double(f->loc, n);
            }
            if (Ftlx::dyn.unit && (f->attrs & FnAttr::Weak)) {
                // Another file's definition may win: the body moves to a function of its own, and calls go through the
                // name.
                unit_name(n, true, Ftlx::dyn.hidden(f->name));
                Func* own = internal_func(interner().intern("__ftlx_weak." + n), f->ty->base, f->ty->params);
                own->ty = f->ty, own->params = std::move(f->params), own->locals = std::move(f->locals),
                own->body = f->body;
                own->hidden = f->hidden, own->attrs = f->attrs, own->is_noexcept = f->is_noexcept;
                f->params.clear(), f->locals.clear(), f->body = nullptr;
                x.exports.push_back({n, fn_id(own)});
                import_function(f, n);
                changed = true;
                continue;
            }
            if (Ftlx::dyn.meets() || Ftlx::apple)
                unit_name(
                    n, for_others(f) || c_inline, Ftlx::dyn.hidden(f->name));  // (several files may have an instance)
            if (!Ftlx::dyn.unit && Ftlx::dyn.shared && Ftlx::dyn.hidden(f->name)) continue;
            x.exports.push_back({n, fn_id(f)});
            if (!twin.empty() && twin != n) {
                if (Ftlx::dyn.meets() || Ftlx::apple) unit_name(twin, for_others(f), Ftlx::dyn.hidden(f->name));
                x.exports.push_back({twin, fn_id(is_split(f) ? gnu_part(f) : f)});
            }
            changed = true;
        } else if (!f->lazy && f->referenced) {
            // g++'s library for ARM64 has these for long double only, which has _Float128's format there.
            if (Ftlx::arm64)
                for (StringView name : {"_ZSt8to_charsPcS_DF128_", "_ZSt10from_charsPKcS0_RDF128_"})
                    if (n.starts_with(name)) n.replace(name.size() - 6, 6, "e");
            if (!Ftlx::dyn.shared && !ext().offered_.contains(n)) continue;
            if (f->attrs & FnAttr::Weak) x.optional.insert(n);
            if (is_split(f)) gnu_import_split(f);
            else import_function(f, n);
            changed = true;
        }
    }
    if (Ftlx::itanium && cxx()) changed |= gnu_classes();
    if (Ftlx::dyn.export_all && !Ftlx::dyn.shared && !Ftlx::dyn.system)
        for (Var* v : ext().rt_vars_)
            if (String n = library_symbol(interner().name(v->name)); can_change(v) && ext().wanted_.insert(n).second) {
                v->referenced = true;
                x.var_exports.push_back({n, v});
                changed = true;
            }
    for (usize i = 0; i < prog_.globals.size(); ++i) {  // (sharing a thread_local may add one)
        Var* v = prog_.globals[i];
        if (!v || !ext().user_vars_.contains(v) || (Ftlx::dyn.system && ext().rt_vars_.contains(v))
            || x.var_imports.contains(v) || x.var_calls.contains(v) || ext().exported_.contains(v))
            continue;
        String n(interner().name(v->name));
        // (std::string s; is _Z1sB5cxx11)
        if (Ftlx::itanium && !ext().ns_tags_.empty() && !extern_c_vars_.contains(v->name))
            if (const String tags = gnu_tags(v->ty, nullptr, 0, nullptr); !tags.empty())
                n = "_Z" + std::to_string(n.size()) + n + tags;
        if (v->weak_undef && Ftlx::dyn.shared && v->referenced)
            v->weak_undef = false, v->undefined = true, x.optional.insert(n);
        const bool refused = long_double_in(v->ty);
        if (v->undefined) {
            if (!v->referenced || !(Ftlx::dyn.shared || ext().offered_.contains(n) || by_wrapper(v, n, ext().offered_))) continue;
            if (refused) refuse_long_double(v->loc, n);
            if (v->tls && Ftlx::class_tables) import_thread_local(v, n);
            else x.var_imports[v] = n;
            v->undefined = v->tls_undef = false;
        } else {
            if (v->weak_undef || (!Ftlx::dyn.shared && !Ftlx::dyn.export_all && !asked(n) && !by_wrapper(v, n, ext().wanted_))) continue;
            ext().exported_.insert(v);
            if (refused && ext().weak_vars_.contains(v)) continue;
            if (refused && !Ftlx::dyn.hidden(v->name)) refuse_long_double(v->loc, n);
            if (Ftlx::dyn.meets() || Ftlx::apple) unit_name(n, ext().weak_vars_.contains(v), Ftlx::dyn.hidden(v->name));
            if (!Ftlx::dyn.unit && Ftlx::dyn.shared && Ftlx::dyn.hidden(v->name)) continue;
            x.var_exports.push_back({n, v});
            if (v->tls && Ftlx::class_tables) touch_export(n), export_thread_local(v, n);
        }
        changed = true;
    }
    if (Ftlx::class_tables) changed |= cxx_variables();
    if (Ftlx::dyn.none) changed |= no_libc();
    if (Ftlx::dyn.system) {
        changed |= thread_exit();
        changed |= order_statics();
        if (!Ftlx::dyn.shared && !Ftlx::own_runtime) changed |= system_entry();  // (macOS: FTLC's own start code)
        changed |= use_system();
    } else if (Ftlx::dyn.shared && !Ftlx::dyn.none) {
        if (Func* f = runtime_func("__ftl_guard_release"); f && !contains(ext().kept_, f)) ext().kept_.push_back(f);
        changed |= order_statics();
        changed |= import_runtime();
        // (a link of .o files into a library: what they need of the runtime was offered above, but this part is the
        // program's)
        erase_if(x.exports, [&](const auto& e) { return x.imports.contains(func_by_id_[e.second]); });
        erase_if(
            x.var_exports, [&](const auto& e) { return ext().rt_vars_.contains(e.second) && can_change(e.second); });
        for (Var* v : ext().rt_vars_)
            if (can_change(v) && !x.var_imports.contains(v)) {
                x.var_imports[v] = library_symbol(interner().name(v->name));
                v->written = true;
            }
    }
    return changed;
}

// The type a call of it is made with: a member's object is an argument like the others.
Type* PluginParser::outside_type(Func* f) {
    if (!f->cls || f->is_static) return visible_func_type(f);
    const usize sret = f->ty->base->is_aggregate();
    ThinVec<Type*> ps(f->ty->params.begin() + isize(sret), f->ty->params.end());
    return func(f->ty->base, std::move(ps), true);
}
// The system's setjmp and its like return a second time, to where they were called: no function of ours may be between.
// The one that is called gets the address as one more argument and jumps there. Its name tells FTLC what it does.
Expr* PluginParser::call_returning_twice(Func* f, Vec<Expr*>& args, SrcLoc loc) {
    if (Ftlx::dyn.left_open() && !f->body && !f->cls && !in_runtime() && IR::returns_twice(symbol_of(f)))
        fatal(loc, "on Windows '{}' of Microsoft's C library can't be called from here", interner().name(f->name));
    if (!Ftlx::dyn.system || f->runtime || f->body || f->cls || in_runtime()
        || args.size() != f->ty->params.size() || args.size() > 2)
        return nullptr;
    if (!IR::returns_twice(symbol_of(f))) return nullptr;
    const u32 n = u32(args.size());
    Vec<Type*> types(f->ty->params.begin(), f->ty->params.end());
    types.push_back(long_type);
    static constexpr const char* names[] = {"__ftlx_vfork", "__ftlx_setjmp", "__ftlx_sigsetjmp"};
#if defined(FTL_ARCH_A64)
    // mov x16, xN; br x16 (a function's first instruction may allow only x16 and x17)
    Func* jump = naked(names[n], f->ty->base, types, {0xAA0003F0u | n << 16, 0xD61F0200u}, true);
#else
    static constexpr const char* text[] = {"jmp *%rdi", "jmp *%rsi", "jmp *%rdx"};
    Func* jump = naked(names[n], f->ty->base, types, text[n], true);
#endif
    jump->name = interner().intern(n == 0 ? "vfork" : n == 1 ? "setjmp" : "sigsetjmp");
    jump->attrs |= FnAttr::Internal;  // (the name isn't the program's: others don't get it)
    args.push_back(fn_word(f));
    return call(jump, std::move(args), loc);
}
// A call of a variadic function another module may define: SysV needs to know the arguments' types.
Expr* PluginParser::call_outside(Func* f, Vec<Expr*>& args, SrcLoc loc) {
    if (Expr* c = call_returning_twice(f, args, loc)) return c;
    if (Ftlx::class_tables && f->ty->variadic && f->dispatch_of() && !unevaluated())
        return call_variadic_virtual(f->dispatch_of(), args, loc);
    if (!defined_outside(f)) return nullptr;
    if (Ftlx::dyn.left_open() && system_variadic(f) && !ext().imports.contains(f)) import_address(f, String(interner().name(f->name)));
    return call_through_pointer(func_address(f, loc), outside_type(f), args, loc);
}
bool PluginParser::defined_outside(const Func* f) {
    if (system_variadic(f)) return true;
    if (f->ty->variadic && f->c_runtime && !f->user_def && !f->cls && !in_runtime() && !Ftlx::dyn.libs.empty()
        && is_replaced(interner().name(f->name)))
        return true;
    if (Ftlx::dyn.system && c_named(f) && Ftlx::dyn.owns(interner().name(f->name))) return false;  // (declared by the system's headers)
    // (what is compiled last, as destructors of thread_locals, finds the import's stub as its body)
    return Ftlx::dynamic_image && f->ty->variadic && !f->runtime && ((!f->body && !f->lazy) || ext().imports.contains(f))
        && (Ftlx::class_tables || !f->cls);
}

}
}
