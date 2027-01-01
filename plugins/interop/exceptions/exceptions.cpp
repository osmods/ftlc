// Exceptions across files: a record for each type that is thrown.
namespace Ftl {
namespace {

// Exceptions.
// The C runtime throws only what a function it was given throws. (With real pointers every indirect call may: through
// abort and the signal handlers that would be all of it, free too.)
bool PluginParser::can_raise(const Func* f) {
    if (!f->c_runtime || interner().name(f->name).starts_with("__ftl_co")) return true;
    return any_of(f->ty->params, [](const Type* t) {
        while (t->is_ptr() && t->base->is_ptr()) t = t->base;  // (a coroutine's frame starts with a function's address)
        return t->is_ptr() && t->base->kind == TypeKind::Func;
    });
}
Expr* PluginParser::alloc_exception(Var* p, Type* t, SrcLoc loc) {
    if (Ftlx::other_std) return gnu_exc_alloc(p, t, loc);
    ext().marking_ = true;
    Expr* a = exc_alloc(p, t, loc);
    ext().marking_ = false;
    Var* g = nullptr;
    String name = "__ftlx_thrown<" + type_key(t) + ">";
    for (const ThrownType& x : ext().thrown_)
        if (same_type(x.t, t)) g = x.g;
    if (!g) {
        g = new_global(name, array(long_type, 1));
        g->has_init = g->referenced = true;
        ext().thrown_.push_back({t, g});
    }
    Expr* at = bin(ExprKind::Sub, long_type, cast(var_ref(p, loc), long_type), int_lit(8, long_type));
    return comma(a, assign(deref(cast(at, ptr(long_type)), loc), cast(addr_of(var_ref(g, loc)), long_type)));
}
// FTLC's number of the type thrown: the same in every file. The code asks it only for these two, else the record.
int PluginParser::exception_number(int id) {
    if (!Ftlx::class_tables) return id;
    static const u32 cancel = interner().intern("__ftl_co_cancel_t");
    Type* t = exc_types_[usize(id) - 1];
    return t->nullp ? 2 : t->is_struct() && !t->sd->user_class && !t->sd->tmpl && t->sd->name == cancel ? 3 : 1;
}

void PluginParser::fill_thrown(ThrownType x) {
    SrcLoc loc{};
    Type* t = x.t;
    Func* drop = nullptr;
    if (t->is_owning() || (t->is_struct() && full_dtor(t))) {
        Func* f = internal_func(interner().intern("__ftlx_drop<" + type_key(t) + ">"), void_type, {ptr(void_type)});
        Override in_f(fn_, f);
        Override no_check(no_exc_check_, true);
        f->locals.resize(f->params.size());
        f->body = block_of({expr_stmt(destroy_any(deref(cast(var_ref(f->params[0], loc), ptr(t)), loc)), loc)}, loc);
        drop = f;
    }
    Vec<TableWord> w{type_record(t), drop, i64(t->align > 16 ? t->align : 16), i64(t->is_ptr() && t->nullp), 0, 0, 0};
    auto add = [&](Type* c, i64 code) { ++w[6].v, w.push_back(type_record(c)), w.push_back(code); };
    // A pointer is also caught by one to a more qualified type.
    auto pointers = [&](Type* to, u8 cv, i64 code) {
        for (u8 q = 0; q < 4; ++q)
            if ((q & cv) == cv) add(ptr(q ? Types::qual(to, q) : to), code);
    };
    if (t->is_struct()) {
        for (auto& [b, off] : subobjects(t))
            if (b->sd != t->sd && catchable_base(b, t)) add(b, i64(off) + 1);
    } else if (t->is_ptr() && !t->nullp && !t->mem_of && t->base) {
        Type* to = Types::unqual(t->base);
        u8 cv = Types::pointee_cv(t) & 3;
        pointers(to, cv, 1);
        if (to->kind != TypeKind::Func) pointers(void_type, cv, 1);
        else if (to->nx) {
            Type* plain = arena().make<Type>(*to);
            plain->nx = false, plain->ptr_cache = nullptr;
            pointers(plain, 0, 1);
        }
        if (to->is_struct() && to->sd->complete)
            for (auto& [b, off] : subobjects(to)) {
                if (b->sd == to->sd || !catchable_base(b, to)) continue;
                i64 code = i64(off) + 1;
                u32 inner = 0;
                if (const VBase* v = vbase_path(b, to, &inner)) code = -1 - (i64(inner) << 32 | v->ptr_offset);
                pointers(b, cv, code);
            }
    }
    data_words(x.g, w);
    put_typeid(x.g, 32, t);
    x.g->relocs().push_back({40, i32(str_literal(exc_type_name(t), loc)->ival)});
}

// What makes a thread's objects (rt/dl.c) is called wherever the first of them is used, also in a destructor while an
// exception is on its way. The constructors must not see that exception: a function that looks at the flag takes it to
// be clear when it is entered. An exception of their own ends the program, as C++ has it. Nothing is thrown out of this
// function, so its callers don't look: can_raise.
void PluginParser::exc_aside() {
    Func* f = runtime_func("__ftl_x_tls_make");
    if (!f || !f->referenced) return;
    SrcLoc loc{};
    ext().aside_ = f;
    f->is_noexcept = f->strict_noexcept = true, f->lazy = nullptr;
    f->params.clear();
    f->params.push_back(new_var(0, f->ty->params[0]));
    f->locals = f->params;
    Override in(fn_, f);
    Override no_check(no_exc_check_, true);
    Vec<Stmt*> list;
    auto add = [&](Expr* e) { list.push_back(expr_stmt(e, loc)); };
    Vec<Pair<Var*, Var*>> kept;
    for (Var* v : {exc_active_, exc_obj_, exc_type_}) {
        kept.push_back({v, new_temp(v->ty, loc)});
        add(assign(var_ref(kept.back().second, loc), var_ref(v, loc)));
    }
    auto parked = [&](ExprKind by) {
        add(assign(
            var_ref(exc_parked_, loc), bin(by, int_type, var_ref(exc_parked_, loc), var_ref(kept[0].second, loc))));
    };
    parked(ExprKind::Add);
    add(assign(var_ref(exc_active_, loc), int_lit(0, int_type)));
    add(call(rt_func("__ftl_x_tls_run"), {var_ref(f->params[0], loc)}, loc));
    if (prog_.uncaught)
        add(when(bin(ExprKind::Ne, int_type, var_ref(exc_active_, loc), int_lit(0, int_type)),
            call(prog_.uncaught, {}, loc), loc));
    parked(ExprKind::Sub);
    for (auto [v, was] : kept) add(assign(var_ref(v, loc), var_ref(was, loc)));
    f->body = block_of({}, loc);
    f->body->list().assign(list.begin(), list.end());
}

// Called where FTLC has built its functions over all exception types: these look at the record instead.
void PluginParser::exc_finish() {
    if (!Ftlx::class_tables) return;
    SrcLoc loc{};
    catch_all_ = true;  // (another file may have a handler)
    prog_.has_handlers = true;
    if (Ftlx::other_std) return gnu_exc_finish();
    if (!ext().caught_) ext().caught_ = new_global("__ftlx_caught", array(long_type, 1));
    Vec<TableWord> w{0};
    for (Type* t : exc_types_) w.push_back(type_record(t));
    data_words(ext().caught_, w);
    ext().caught_->has_init = ext().caught_->referenced = true;
    {
        Override in(fn_, exc_isa_);
        Expr* type = index(var_ref(ext().caught_, loc), var_ref(exc_isa_->params[1], loc), loc);
        exc_isa_->body = block_of(
            {return_of(call(rt_func("__ftl_x_isa"), {var_ref(exc_obj_, loc), cast(type, ptr(long_type))}, loc), loc)},
            loc);
    }
    {
        Override in(fn_, exc_free_);
        exc_free_->body = block_of({expr_stmt(call(rt_func("__ftl_x_exc_free"),
                                                  {cast(var_ref(exc_free_->params[0], loc), ptr(void_type))}, loc),
                                       loc)},
            loc);
    }
    exc_outside();
}
// What functions of other files may do with exceptions.
void PluginParser::exc_outside() {
    for (auto& [f, name] : ext().imports)
        if (!f->is_noexcept && can_raise(f)) const_cast<Func*>(f)->may_throw = true;
        else if (Ftlx::other_std && !f->c_runtime)
            const_cast<Func*>(f)->exc_checks =
                true;  // (g++'s may call this program's, which take the flag to be clear)
    exc_aside();
    drain_lazy();
}
void PluginParser::exc_current() {
    SrcLoc loc{};
    auto info = [&](Var* obj, int k) {
        return call(rt_func("__ftl_x_exc_info"), {var_ref(obj, loc), int_lit(k, int_type)}, loc);
    };
    if (const Entry* e = std_entry(interner().intern("__ftl_exc_type_info")); e && e->kind == EntryKind::Func)
        if (Func* f = static_cast<Func*>(e->p); f->referenced && !f->body && exc_active_ && !Ftlx::other_std) {
            Override in(fn_, f);
            f->body = block_of({return_of(cast(info(exc_hobj_, 4), f->ty->base), loc)}, loc);
        }
    const Entry* e = hook_entry(HookId::lib_exc_current);
    if (!e || e->kind != EntryKind::Func) return;
    Func* f = static_cast<Func*>(e->p);
    if (f->body || f->ty->params.size() != 1) return;
    f->params.clear();
    f->params.push_back(new_var(0, f->ty->params[0]));
    f->locals = f->params;
    Override in(fn_, f);
    Override no_check(no_exc_check_, true);
    Stmt* body = mk_stmt(StmtKind::Block, loc);
    if (!exc_active_ || Ftlx::other_std) {
        f->body = block_of({return_of(cast(int_lit(0, long_type), f->ty->base), loc)}, loc);
        return;
    }
    const Entry* we = hook_entry(HookId::lib_exc_what);
    if (Type* xt = we && we->kind == EntryKind::Func ? static_cast<Func*>(we->p)->ty->params[0]->base : nullptr) {
        Var* k = new_temp(long_type, loc);
        body->list().push_back(expr_stmt(
            assign(var_ref(k, loc),
                call(rt_func("__ftl_x_isa"),
                    {var_ref(exc_obj_, loc), cast(addr_of(var_ref(type_record(xt), loc)), ptr(long_type))}, loc)),
            loc));
        Stmt* s = mk_stmt(StmtKind::If, loc);
        s->expr = bin(ExprKind::Ne, int_type, var_ref(k, loc), int_lit(0, long_type));
        Expr* at = bin(ExprKind::Add, long_type, cast(var_ref(exc_obj_, loc), long_type),
                       bin(ExprKind::Sub, long_type, cast(var_ref(k, loc), long_type), int_lit(1, long_type)));
        s->body = expr_stmt(
            assign(deref(var_ref(f->params[0], loc), loc), lib_call(HookId::lib_exc_what, {cast(at, ptr(xt))}, loc)),
            loc);
        body->list().push_back(s);
    }
    body->list().push_back(return_of(cast(info(exc_obj_, 5), f->ty->base), loc));
    f->body = body;
    drain_lazy();
}

}
}
