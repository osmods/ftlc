// Pointers to members in g++'s form.
namespace Ftl {
namespace {

// Pointers to member functions (Ftlx::two_words).
// The number a pointer to a virtual function holds; false: it isn't one.
bool PluginParser::gnu_member_slot(i64 id, i64& word) {
    const usize k = usize(id - Ftlx::first_fn);
    const Func* v = id >= Ftlx::first_fn && k < func_by_id_.size() ? func_by_id_[k]->dispatch_of() : nullptr;
    return v && (word = 8 * gnu_slot(v) + 1, true);
}
// b: an object's address and mt's value, about to be called: they become the address its function wants and the
// function. A constant is known.
void PluginParser::gnu_member_call(Expr* b, Type* mt) {
    SrcLoc loc = b->loc;
    Type *obj = b->a->ty, *fn = ptr(mt->base);
    auto as = [&](Expr* e, Type* t) { return un(ExprKind::Cast, t, e); };
    if (b->b->kind == ExprKind::Int) {
        Expr* c = new (ast_alloc(sizeof(Expr), alignof(Expr))) Expr();
        *c = *b->b;
        c->ty = fn;
        b->b = c;
        return;
    }
    Var *o = new_temp(obj, loc), *p = new_temp(mt, loc), *f = new_temp(fn, loc);
    auto word = [&] { return as(var_ref(p, loc), long_type); };
    auto run = [&](Type* t, Expr* there, Expr* here) {
        return cond_of({t, call(rt("__builtin_is_constant_evaluated"), {}, loc), there, here}, loc);
    };
    auto at = [&](Expr* a) { return pun(deref(as(a, ptr(long_type)), loc)); };
    Expr* moved = as(bin(ExprKind::Add, long_type, as(var_ref(o, loc), long_type),
                         bin(ExprKind::Shr, long_type, word(), int_lit(48, int_type))),
        obj);
    b->a = comma(comma(assign(var_ref(o, loc), b->a), assign(var_ref(p, loc), b->b)),
        assign(var_ref(o, loc), run(obj, var_ref(o, loc), moved)));
    b->a = comma(b->a, var_ref(o, loc));
    Expr* first = bin(ExprKind::BitAnd, long_type, word(), int_lit((i64{1} << 48) - 1, long_type));
    Expr* slot = at(bin(ExprKind::Add, long_type, at(as(var_ref(o, loc), long_type)),
        bin(ExprKind::Sub, long_type, first, int_lit(1, long_type))));
    Expr* is_virtual = bin(
        ExprKind::Ne, int_type, bin(ExprKind::BitAnd, long_type, word(), int_lit(1, long_type)), int_lit(0, long_type));
    b->b = assign(
        var_ref(f, loc), run(fn, as(var_ref(p, loc), fn), as(cond_of({long_type, is_virtual, slot, first}, loc), fn)));
}
// A pointer to a base's member as one to a derived class's, or back: delta more to add to 'this'.
Expr* PluginParser::gnu_member_cast(Expr* e, Type* to, i64 delta) {
    SrcLoc loc = e->loc;
    if (e->kind == ExprKind::Int && !e->ival) return int_lit(0, to, loc);
    if (delta != i16(delta))
        fatal(loc, "a pointer to a member function can't move by {} bytes with -fabi=gnu (32767 at most)", delta);
    Var* v = new_temp(e->ty, loc);
    Expr* set = assign(var_ref(v, loc), e);
    auto word = [&] { return un(ExprKind::Cast, long_type, var_ref(v, loc)); };
    Expr* moved =
        un(ExprKind::Cast, to, bin(ExprKind::Add, long_type, word(), int_lit(i64(u64(delta) << 48), long_type)));
    return comma(set,
        cond_of({to, bin(ExprKind::Ne, int_type, word(), int_lit(0, long_type)), moved, int_lit(0, to, loc)}, loc));
}
void PluginParser::gnu_member_data(Var* g, u32 off, const Expr* e) {
    i64 w = e->ival;
    std::memset(g->data().data() + off, 0, 16);
    if (w && !gnu_member_slot(w, w)) put_fn(g, off, w);
    else if (w && Ftlx::arm64) --w, std::memcpy(g->data().data() + off, &w, 8), g->data()[off + 8] = 1;
    else std::memcpy(g->data().data() + off, &w, 8);
}

// Pointers to data members (Ftlx::data_member): null in an object that was just set to zero; null: it has none.
bool PluginParser::gnu_has_member(Type* t) {
    return Ftlx::has_data_member(t);
}
Expr* PluginParser::gnu_nulls(Expr* obj) {
    Expr* r = nullptr;
    usize count = 0;
    Ftlx::each_data_member(obj->ty, 0, [&](u64 at) {
        if (++count > 1024)
            fatal(obj->loc,
                "more than 1024 pointers to data members set to zero at once are not possible with -fabi=gnu yet");
        r = comma(r, assign(pun(member(obj, u32(at), long_type)), int_lit(-1, long_type)));
    });
    return r;
}
// The finished image of a global, also one that is all zero.
void PluginParser::gnu_image(Var* g) {
    if (!g || !g->global || !g->ty || g->undefined || ext().var_imports.contains(g) || !gnu_has_member(g->ty)) return;
    if (g->cdata().empty()) g->data().assign(g->ty->size, 0);
    g->has_init = true;  // (one without may have data already, all zero)
    Ftlx::each_data_member(g->ty, 0, [&](u64 at) {
        if (at + 8 > g->cdata().size()) return;
        i64 v;
        std::memcpy(&v, g->cdata().data() + at, 8);
        std::memcpy(g->data().data() + at, &--v, 8);
    });
}

}
}
