// __float128 as a type of its own beside _Float128.
namespace Ftl {
namespace {

// __float128: FTLC has one type for it and _Float128. g++ has two (its headers specialize templates for both), of one
// form: a second record with the first one's name, which is what FTLC's arithmetic goes by, while types are the same if
// their records are.
Type* PluginParser::float128_type() {
    Type* f = sf_type(S___ftl_f128);
    if (Plugin::float128.own) return Plugin::float128.own;
    Plugin::float128.own = arena().make<Type>();
    Plugin::float128.own->kind = f->kind, Plugin::float128.own->size = f->size, Plugin::float128.own->align = f->align;
    Plugin::float128.own->sd = arena().make<StructDef>(*f->sd);
    return Plugin::float128.own;
}
Expr* PluginParser::with_type(Expr* e, Type* t) {
    if (!is_sf(e->ty) || e->ty->sd->name != t->sd->name) return e;  // (a comparison's result)
    e = arena().make<Expr>(*e);
    e->ty = t;
    return e;
}

}
}
