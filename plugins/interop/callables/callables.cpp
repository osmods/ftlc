// std::function across files.
namespace Ftl {
namespace {

// std::function: the number becomes the address of {manage, call, number}, with the sign bit and FTLC's heap bit.
// FTLC's two functions, which switch over the numbers of this file, start with a call through the record.
Expr* PluginParser::callable(Type* cls, Type* fty, i64 number) {
    SrcLoc loc{};
    String name = "__ftlx_callable<" + std::to_string(number) + "," + wrap_key(fty) + ">";
    Var*& g = ext().callables_[name];
    if (!g) {
        g = new_global(name, array(long_type, 3));
        g->has_init = g->referenced = true;
        const Entry* e = hook_entry(HookId::rt_callable_manage);
        if (!e)
            lib_call("__ftl_callable_manage",
                {int_lit(0, long_type), int_lit(0, ptr(void_type), loc), int_lit(1, int_type)}, loc);
        e = hook_entry(HookId::rt_callable_manage);
        ext().new_callables_.push_back({g, static_cast<Func*>(e->p), dispatcher_for(fty, true), number});
    }
    return bin(ExprKind::Add, long_type, cast(addr_of(var_ref(g, loc)), long_type),
        int_lit(INT64_MIN | (number & 1), long_type));
}
void PluginParser::callable_entry(Func* d, Stmt* body, usize entry) {
    SrcLoc loc{};
    Vec<Type*> ps(d->ty->params.begin(), d->ty->params.end());
    ps.push_back(long_type);
    Func* h = internal_func(interner().intern("__ftlx_via<" + String(interner().name(d->name)) + ">"), d->ty->base, ps);
    h->hidden = d->hidden, h->is_noexcept = d->is_noexcept;
    if (d->hidden) h->params[0]->name = sym_ret_;
    call_address(h, d->ty, d->ty->params.size(), nullptr);
    Override in_d(fn_, d);
    Var* id = d->params[d->hidden];
    Expr* rec = bin(ExprKind::BitAnd, long_type, var_node(id, long_type, loc), int_lit(~(INT64_MIN | 1), long_type));
    Expr* c = mk(ExprKind::Call, d->ty->base->is_aggregate() ? void_type : d->ty->base, loc);
    c->fn = h;
    use(h);
    for (Var* p : d->params) c->args().push_back(p == id ? entry_of(rec, 2) : var_node(p, p->ty, loc));
    c->args().push_back(entry_of(rec, i64(entry)));
    Stmt* r = mk_stmt(StmtKind::Return, loc);
    Stmt* arm = mk_stmt(StmtKind::Block, loc);
    if (c->ty->kind == TypeKind::Void) arm->list().push_back(expr_stmt(c, loc));
    else r->expr = c;
    arm->list().push_back(r);
    // (made in this module: no need to leave it)
    Stmt* other = mk_stmt(StmtKind::If, loc);
    other->expr = bin(ExprKind::Ne, int_type, entry_of(rec, i64(entry)), fn_word(d));
    other->body = arm;
    arm = block_of({other, expr_stmt(assign(var_node(id, long_type, loc), entry_of(rec, 2)), loc)}, loc);
    Stmt* s = mk_stmt(StmtKind::If, loc);
    s->expr = bin(ExprKind::Lt, int_type, var_node(id, long_type, loc), int_lit(-(i64{1} << 40), long_type));
    s->body = arm;
    body->list().insert(body->list().begin(), s);
}

// h's body: a call of the function at target (default: h's last parameter) with h's first n parameters.
void PluginParser::call_address(Func* h, Type* fty, usize n, Expr* target) {
    if (!target) target = var_ref(h->params.back(), SrcLoc{});
    ext().quiet_ = h->is_noexcept;
    if (needs_marshalling(fty, 0)) marshal_call(h, fty, fty->base->is_aggregate(), n, target);
    else direct_call(h, fty, 0, n, target);
    ext().quiet_ = false;
}

}
}
