// What several files define: inline variables, thread-locals, start code.
// C++ across separately compiled files (Ftlx::class_tables). FTLC numbers classes, exception types and the callables
// in std::function over the whole program. Here an object, an exception and a std::function hold the address of a
// constant record instead, and what two files have to agree on goes by name. During constant evaluation FTLC's class
// numbers stay; image_classes() replaces them in the finished data.
#include "version.h"

namespace Ftl {
namespace {

// (The two forms of classes, -fabi=gnu and -fabi=ftlc, don't fit together: their names differ, so nothing of one is
// taken for the other's.)
static String form_suffix() { return String("@") + ftlc_public_version + (Ftlx::itanium ? "-gnu" : ""); }
static String versioned(String s) { return s + form_suffix(); }

// The name other files know a C++ function by; empty if it is this file's own.
String PluginParser::cxx_name(Func* f, bool library) {
    if (Ftlx::itanium && cxx() && !f->link) {
        String s = gnu_symbol(f);
        // Clang has no whole-object constructor of an abstract class, and its whole-object destructor is a trap.
        const bool part = !f->body && f->cls && f->cls->is_struct() && (f->is_ctor || f->method == S_dtor) && first_pure(f->cls);
        if (String twin = offers(s) && !part ? String() : gnu_twin(f); !twin.empty() && (offers(twin) || (part && Ftlx::dyn.unit)))
            return twin;
        if (!s.empty()) return s;
    }
    return linking_name(f, library);
}
String PluginParser::linking_name(Func* f, bool library) {
    String r;
    if (!cxx() || (f->runtime && (!library || f->c_runtime)) || f->link || !put_func(f, r)) return "";
    return versioned(r);
}

}
}
namespace Ftl {
namespace {

bool PluginParser::is_exported(const String& name) const {
    if (Ftlx::dyn.shared || Ftlx::dyn.export_all || ext().wanted_.contains(name)) return true;
    return any_of(Ftlx::dyn.libs, [&](const Ftlx::Library& l) { return l.defines.contains(name); });
}

// Thread-locals: FTLC makes all of a module's in one function, at a thread's first use of one. That function calls the
// same one of each module whose thread-locals this one uses.
static String touch_name(const String& name) {
    // G++ calls it before each use too, if there is one.
    if (Ftlx::itanium && !name.contains('@'))
        return "_ZTH" + (name.starts_with("_Z") ? name.substr(2) : std::to_string(name.size()) + name);
    return name.substr(0, name.find('@')) + ".touch" + form_suffix();
}
void PluginParser::touch_import(const String& name) {
    if (!cxx()) return;
    SrcLoc loc{};
    Func* f = internal_func(interner().intern("__ftlx_touch<" + name + ">"), void_type, {});
    f->is_noexcept = true;
    ext().optional.insert(touch_name(name));  // (C code has none)
    import_function(f, touch_name(name));
    Func* lazy = tls_lazy_func(loc);
    Override in_lazy(fn_, lazy);
    Stmt* s = mk_stmt(StmtKind::If, loc);
    s->expr = bin(ExprKind::Ne, int_type, cast(func_address(f, loc), long_type), int_lit(0, long_type));
    s->body = expr_stmt(call(f, {}, loc), loc);
    lazy->body->list().push_back(s);
    ext().touches_.push_back(s);
}
void PluginParser::touch_export(const String& name) {
    if (!cxx()) return;
    SrcLoc loc{};
    if (!ext().touch_) {
        ext().touch_ = internal_func(interner().intern("__ftlx_touch"), void_type, {});
        Func* lazy = tls_lazy_func(loc);
        Override in_f(fn_, ext().touch_);
        ext().touch_->body =
            block_of({expr_stmt(when(bin(ExprKind::Eq, int_type, var_ref(tls_flag_, loc), int_lit(0, int_type, loc)),
                                    call(lazy, {}, loc), loc),
                         loc)},
                loc);
    }
    if (Ftlx::dyn.meets() || Ftlx::apple) unit_name(touch_name(name), true, false);
    ext().exports.push_back({touch_name(name), fn_id(ext().touch_)});
}

// macOS: another file's code gets the address of a C++ thread_local, and the object made, by a call of _ZTW<name>; a
// library of clang has no symbol for the variable itself. (__thread and C: the variable.)
static String wrapper_name(const String& name) {
    return "_ZTW" + (name.starts_with("_Z") ? name.substr(2) : std::to_string(name.size()) + name);
}
bool PluginParser::by_wrapper(const Var* v, const String& name, const UnorderedSet<String>& in) const {
    return Ftlx::apple && Ftlx::itanium && cxx() && v->tls && in.contains(wrapper_name(name));
}
void PluginParser::import_thread_local(Var* v, const String& name) {
    Ftlx::ProgramExt& x = ext();
    if (Ftlx::apple && Ftlx::itanium && cxx() && (!offers(name) || by_wrapper(v, name, ext().offered_))) {
        const String w = wrapper_name(name);
        if (v->ty->kind == TypeKind::Ref)
            fatal(v->loc, "'{}': a thread_local reference of another file is not supported on macOS", interner().name(v->name));
        Func* f = internal_func(interner().intern("__ftlx_wrapper<" + name + ">"), ptr(void_type), {});
        f->is_noexcept = true;
        import_function(f, w);
        x.var_calls[v] = f;
        return;
    }
    if (v->tls_undef) touch_import(name);
    x.var_imports[v] = name;
}
void PluginParser::export_thread_local(Var* v, const String& name) {
    if (!(Ftlx::apple && Ftlx::itanium && cxx())) return;
    SrcLoc loc{};
    Func* f = internal_func(interner().intern("__ftlx_address<" + name + ">"), ptr(void_type), {});
    f->is_noexcept = true;
    Override in_f(fn_, f);
    Stmt* r = mk_stmt(StmtKind::Return, loc);
    r->expr = cast(addr_of(use_var(v, loc)), ptr(void_type));
    f->body = block_of({r}, loc);
    const String w = wrapper_name(name);
    unit_name(w, ext().weak.contains(name), false);
    ext().exports.push_back({w, fn_id(keeping_registers(f))});
}

// Variables: definitions that several files may hold are used through their name, so that all use the first one loaded.
bool PluginParser::share_variable(Var* v, const String& name) {
    Ftlx::ProgramExt& x = ext();
    if (ext().exported_.contains(v) || x.var_imports.contains(v) || x.var_calls.contains(v)) return false;
    if (v->undefined) {
        if (!v->referenced || !(Ftlx::dyn.shared || ext().offered_.contains(name) || by_wrapper(v, name, ext().offered_))) return false;
        if (v->tls) import_thread_local(v, name);
        else x.var_imports[v] = name;
        v->undefined = v->tls_undef = false;
        return true;
    }
    if (!is_exported(name) && !by_wrapper(v, name, ext().wanted_)) return false;
    // macOS: nobody looks for it in the program first, and a library may use its own without asking: the one way to have
    // the same as it.
    if (Ftlx::apple && offers(name)) {
        if (v->tls && !ext().plain_tls.contains(v)) touch_import(name);
        x.var_imports[v] = name;
        v->referenced = v->written = true;
        return true;
    }
    ext().exported_.insert(v);
    if (Ftlx::dyn.meets() || Ftlx::apple) unit_name(name, true, false);
    x.var_exports.push_back({name, v});
    if (v->tls) x.shared_tls.insert(v);
    if (v->tls && !x.plain_tls.contains(v) && !ext().std_vars_.contains(v)) export_thread_local(v, name);
    if (v->tls && ext().inline_vars_.contains(v) && !ext().std_vars_.contains(v)) touch_export(name);
    return true;
}

bool PluginParser::cxx_variables() {
    bool changed = false;
    for (; ext().seen_globals_ < prog_.globals.size(); ++ext().seen_globals_) {
        Var* v = prog_.globals[ext().seen_globals_];
        if (v) ext().by_name_[v->name] = v;
    }
    // Static members and variables in a namespace.
    for (usize i = 0; i < prog_.globals.size(); ++i) {
        Var* v = prog_.globals[i];
        if (!v || !v->global || v->alias || v->fold_only || ext().settled_vars_.contains(v)
            || ext().rt_vars_.contains(v))
            continue;
        if (v->is_const && v->ty->is_scalar() && !v->undefined && !v->addr_taken && !ext().late_members_.contains(v))
            continue;  // (every file knows the value)
        if (!v->undefined) ext().settled_vars_.insert(v);
        String n;
        if (ext().user_vars_.contains(v) || (v->undefined && !v->referenced) || !put_var(v, n)) continue;
        const String symbol = Ftlx::itanium ? gnu_symbol(v) : String();
        const bool defined = !v->undefined;
        bool hidden = false;
        if (auto ns = ext().var_ns_.find(v); Ftlx::dyn.shared && defined && ns != ext().var_ns_.end()) {
            const String in = ns_prefix(ns->second), name(interner().name(v->name));
            hidden = Ftlx::dyn.hidden(name.starts_with(in) ? v->name : interner().intern(in + name));
        }
        if (hidden && !Ftlx::dyn.unit) continue;
        if (share_variable(v, symbol.empty() ? versioned(n) : symbol)) {
            changed = true;
            if (hidden) ext().hidden.insert(symbol.empty() ? versioned(n) : symbol);
            if (defined) ext().once_.insert(v);
        }
    }
    // Static variables of inline functions, with their guards.
    UnorderedMap<String, usize> count;
    for (const FnStatic& s : fn_statics_) {
        if (!s.fn || !s.var || s.var->tls || !everywhere(s.fn) || !s.fn->body) continue;
        String f = linking_name(s.fn, true);
        if (f.empty()) continue;
        if (String symbol = Ftlx::itanium ? gnu_local(s.fn, s.name, s.var) : String(); !symbol.empty()) {
            changed |= share_variable(s.var, "_Z" + symbol);  // (its guard: gnu_static)
            continue;
        }
        String n = f + "::" + String(interner().name(s.name));
        if (usize k = count[n]++) n += "#" + std::to_string(k);
        changed |= share_variable(s.var, n);
        if (auto it = ext().by_name_.find(interner().intern(String(interner().name(s.var->name)) + ".guard"));
            it != ext().by_name_.end())
            changed |= share_variable(it->second, n + ".guard");
    }
    if (Ftlx::itanium) changed |= gnu_shares();
    // typeid compares addresses.
    for (auto& [v, t] : ext().typeids_)
        if (String n = "typeid "; put_type(t, n)) changed |= share_variable(v, versioned(n));
    if (exc_active_)
        for (Var* v : {exc_active_, exc_obj_, exc_type_, exc_hobj_, exc_htype_, exc_parked_}) {
            v->referenced = true;
            ext().plain_tls.insert(v);
            changed |= share_variable(v, versioned(String(interner().name(v->name))));
        }
    // Set before the constructor or destructor of a base with virtual bases is called: that may be in another file.
    if (vb_skip_flag_var_) {
        vb_skip_flag_var_->referenced = true;
        ext().plain_tls.insert(vb_skip_flag_var_);
        changed |= share_variable(vb_skip_flag_var_, versioned(String(interner().name(vb_skip_flag_var_->name))));
    }
    if (Var* next = ext().vtt_next_) {
        ext().plain_tls.insert(next);
        changed |= share_variable(next, versioned(String(interner().name(next->name))));
    }
    return changed;
}

// The global variable a statement of the start code sets.
static Var* stored_variable(const Expr* e) {
    for (; e; e = e->kind == ExprKind::Call ? (e->cargs().empty() ? nullptr : e->cargs()[0]) : e->a) {
        if (e->kind == ExprKind::Var) return e->var && e->var->global ? e->var : nullptr;
        if (e->kind != ExprKind::Comma) continue;
        if (Var* v = stored_variable(e->a)) return v;
        return stored_variable(e->b);
    }
    return nullptr;
}

// Runs only the part of the start code that makes the C++ library's variables.
Func* PluginParser::init_std() {
    if (ext().std_init_) return ext().std_init_;
    SrcLoc loc{};
    ext().std_only_ = new_global("__ftlx_std_only", long_type);
    ext().std_only_->referenced = ext().std_only_->written = true;
    ext().std_init_ = internal_func(interner().intern("__ftlx_std_init"), void_type, {});
    Func* init = global_init_func();
    Override in_f(fn_, ext().std_init_);
    auto set = [&](int v) { return expr_stmt(assign(var_ref(ext().std_only_, loc), int_lit(v, long_type)), loc); };
    ext().std_init_->body = block_of({set(1), expr_stmt(call(init, {}, loc), loc), set(0)}, loc);
    if (Ftlx::dyn.system) {  // (std::cout needs the stream)
        Vec<Stmt*>& list = ext().std_init_->body->list();
        list.insert(list.begin(), expr_stmt(call(rt_func("__ftl_x_s_start"), {}, loc), loc));
        if (Ftlx::windows) list.insert(list.begin(), expr_stmt(call(rt_func("__ftl_x_unit_enter"), {}, loc), loc));
    }
    return ext().std_init_;
}

// Runs after the start code is in its final order. Each module that has an inline variable initializes it at start: the
// first one does it for all. The library's variables come first, in every module: the loader calls init_std (rt/dl.c),
// and so does the start code itself.
void PluginParser::once_list(Vec<Stmt*>& from, bool tls) {
    SrcLoc loc{};
    UnorderedMap<Var*, Stmt*> done;
    Stmt* library = mk_stmt(StmtKind::Block, loc);
    Vec<Stmt*> list;
    for (Stmt* s : from) {
        if (contains(ext().touches_, s)) continue;
        Var* v = s && s->kind == StmtKind::Expr ? stored_variable(s->expr) : nullptr;
        if (!v || !ext().once_.contains(v) || v->tls != tls) {
            list.push_back(s);
            continue;
        }
        if (Stmt* before = done[v]) {
            before->body->list().push_back(s);
            continue;
        }
        bool std = ext().std_vars_.contains(v) && ext().std_only_ && !tls;
        Var* d = new_global(String(interner().name(v->name)) + ".once", long_type);
        d->referenced = d->written = true;
        d->tls = tls;
        if (Ftlx::apple && tls) ext().plain_tls.insert(d);
        const String symbol = Ftlx::itanium ? gnu_symbol(v) : String();
        if (!symbol.empty())
            share_variable(
                d, "_ZGV" + (symbol.starts_with("_Z") ? symbol.substr(2) : std::to_string(symbol.size()) + symbol));
        else if (String n; put_var(v, n)) share_variable(d, versioned(n + ".once"));
        Stmt* i = mk_stmt(StmtKind::If, loc);
        // G++ has one byte of it.
        i->expr = bin(ExprKind::Eq, int_type,
            symbol.empty() ? var_ref(d, loc)
                           : bin(ExprKind::BitAnd, long_type, var_ref(d, loc), int_lit(255, long_type)),
            int_lit(0, long_type));
        // g++ may have made the object at compile time, in its own copy, and count only the destructor: then this copy
        // has no table yet
        if (!symbol.empty() && v->ty->is_class() && v->ty->sd->polymorphic)
            i->expr = bin(ExprKind::LogOr, int_type, i->expr,
                bin(ExprKind::Eq, int_type, deref(cast(addr_of(var_ref(v, loc)), ptr(long_type)), loc),
                    int_lit(0, long_type)));
        i->body = block_of({expr_stmt(assign(var_ref(d, loc), int_lit(1, long_type)), loc), s}, loc);
        done[v] = i;
        if (std && library->list().empty()) list.push_back(expr_stmt(call(ext().std_init_, {}, loc), loc));
        (std ? library->list() : list).push_back(i);
    }
    if (tls) {
        list.insert(list.begin() + !list.empty(), ext().touches_.begin(), ext().touches_.end());  // (after "flag = 1")
    } else if (ext().std_only_) {
        library->list().push_back(mk_stmt(StmtKind::Return, loc));
        Stmt* i = mk_stmt(StmtKind::If, loc);
        i->expr = bin(ExprKind::Ne, int_type, var_ref(ext().std_only_, loc), int_lit(0, long_type));
        i->body = library;
        list.insert(list.begin(), i);
    }
    from.assign(list.begin(), list.end());
}
void PluginParser::init_once() {
    if (global_init_ && global_init_->body && (ext().std_only_ || !ext().once_.empty())) {
        Override in_init(fn_, global_init_);
        once_list(global_init_->body->list(), false);
    }
    if (tls_lazy_ && tls_lazy_->body && (!ext().touches_.empty() || !ext().once_.empty())) {
        Override in_lazy(fn_, tls_lazy_);
        once_list(tls_lazy_->body->list(), true);
    }
}

}
}
