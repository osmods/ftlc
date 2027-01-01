// what files have to agree on about templates.
// Upstream sees the whole program: an explicit specialization is there or it isn't. Here it may be in another file, and a file that only declares it
// must not use the general one instead.

namespace Ftl {
namespace {

// Every file that uses such a function has its own copy.
bool PluginParser::ftlx_everywhere(const Func* f) const {
    if (auto it = ext().specials_.find(f); it != ext().specials_.end()) return it->second;
    return f->declared_inline || f->in_class || f->tmpl_inst || f->implicit || f->constexpr_kind >= 2 || !f->def_loc.line  // (what the compiler makes)
        || ext().inline_.contains(f) ;
}

// An explicit specialization of a function: like any other function one file defines it, unless it is inline. That goes by its own declarations, not by the
// template's.
void PluginParser::ftlx_note_special(Func* f, bool is_inline) {
    if (Plugin::class_tables && !in_runtime()) ext().specials_[f] |= is_inline;
}
// The same for a member function of a class template's instance, declared from from to pos_.
void PluginParser::ftlx_note_special(Func* f, usize from) {
    if (!Plugin::class_tables || in_runtime()) return;
    static const u32 sym_constexpr = interner().intern("constexpr");
    bool is_inline = false;
    for (usize k = from; k < pos_ && toks_[k].kind != Tok::LParen; ++k)
        is_inline |= toks_[k].kind == Tok::KwInline || toks_[k].kind == Tok::KwConstexpr
            || (toks_[k].kind == Tok::Ident && (toks_[k].sym == S_inline || toks_[k].sym == sym_constexpr || toks_[k].sym == S_consteval));
    ftlx_note_special(f, is_inline);
    if (is(Tok::Semi) && !f->body) f->lazy = nullptr;  // (the general one's body)
}
// And for a static member of cls, whose declaration begins at from: declared is not defined. static_member_definition() takes it back.
// True: only a declaration, of a member of a class in the instance; upstream looks at the instance's own members only.
bool PluginParser::ftlx_note_special(Type* cls, Var* v, usize from) {
    const Type* c = cls;
    while (c && c->is_struct() && !c->sd->tmpl) c = c->sd->outer;
    if (!Plugin::class_tables || in_runtime() || !c || !c->is_struct()) return false;
    if (!v->spec_def) {
        v->undefined = true;
        for (const LazyStatic& l : lazy_statics_)  // (the general one's start code)
            if (l.var == v) l.fn->body->list()[l.index] = mk_stmt(StmtKind::Empty, v->loc);
    }
    return c != cls && is(Tok::Semi) && from >= 3 && toks_[from - 1].kind == Tok::Gt && toks_[from - 2].kind == Tok::Lt &&
           toks_[from - 3].kind == Tok::KwTemplate;
}
// The specialization of a member template with its body: other files may call it, so it is made even if this one doesn't.
void PluginParser::ftlx_define_special(TemplateDef* m, const Vec<TArg>& args) {
    if (!Plugin::class_tables || in_runtime()) return;
    Override at(pos_, pos_);
    if (Func* f = instantiate_func(m, args)) use(f);
}

// Explicit instantiations: other files may see only the declaration of the template, and count on the instance being here.
Func* PluginParser::ftlx_instantiated(Func* f) {
    if (Plugin::class_tables && !in_runtime()) ext().instances_.insert(f);
    return f;
}
// A member of a class that is instantiated; false: it has a specialization, which isn't.
bool PluginParser::ftlx_instantiates(Func* m) {
    if (ext().specials_.contains(m)) return false;
    if (!m->in_class) ftlx_instantiated(m);
    else if (Plugin::itanium && !in_runtime() && !m->tmpl_inst && !m->implicit && !m->req_unsat && !m->is_pure && deferred_constraint_holds(m)) {
        ext().instantiates_ = true;
        ftlx_instantiated(m);  // (after 'extern template' g++ calls also those that are defined in the class)
        if (!m->body && !m->queued) use(m);
    }
    else if (Plugin::class_tables && !in_runtime() && m->lazy && !m->body && !m->queued && !m->tmpl_inst && !m->implicit && !m->defaulted && !m->req_unsat
             && deferred_constraint_holds(m)) {
        ext().instantiates_ = true;
        use(m);  // (who sees the class has the function, but maybe not the templates it uses)
    }
    return true;
}
// An instance other files may count on. Where something is instantiated explicitly, that is also what its functions use: a file that knows the class
// calls them from its own copy of a function in the class, and may see only the declaration.
bool PluginParser::ftlx_for_others(const Func* f) const {
    return ext().instances_.contains(f) || ((ext().instantiates_ || !ext().instances_.empty()) && f->tmpl_inst && !f->in_class && !f->runtime);
}
// template int S<int>::f(int) const; and the like for constructors, destructors, operators, static members, member templates and functions of a namespace,
// from at on: upstream does nothing for them. Without 'template' it is the declaration of a member outside its class or of a specialization, which
// upstream reads; where it knows the class or the template it comes back here, to one of the ftlx_instantiate().
bool PluginParser::ftlx_instantiate_member(usize at) {
    Override on(Plugin::instantiating, true);
    pos_ = at;
    if (member_specialization()) return true;
    usize last = 0;
    int angle = 0;
    bool function = false;
    for (usize k = at; toks_[k].kind != Tok::Semi && toks_[k].kind != Tok::Eof; ++k) {
        if (toks_[k].kind == Tok::Ident && toks_[k].sym == S_operator && !angle) {  // (what follows may be < or ()
            function = true;
            break;
        }
        function = toks_[k].kind == Tok::LParen && !angle && !(toks_[k - 1].kind == Tok::Ident && toks_[k - 1].sym == S_decltype);
        if (function) break;
        if (opens(toks_[k].kind)) {
            k = closer(k);
            continue;
        }
        angle = max(0, angle + angle_nesting(toks_[k].kind));
        if (toks_[k].kind == Tok::ColonColon && !angle) last = k;
    }
    pos_ = at;
    auto as_special = [&] {  // the declaration of a specialization finds the overload; ftlx_instantiate(name) makes it
        Override special(spec_pending_, true);
        top_level();
        return true;
    };
    if (last <= at) return function && as_special();
    bool args = false;
    for (usize k = last; k > at;) {  // the qualifier, from its end
        usize e = k - 1;
        if (toks_[e].kind == Tok::Gt || toks_[e].kind == Tok::Shr) {
            args = true;
            break;
        }
        if (toks_[e].kind != Tok::Ident || e <= at || toks_[e - 1].kind != Tok::ColonColon) break;
        k = e - 1;
    }
    if (!args) {
        const Type* c = toks_[last - 1].kind == Tok::Ident ? qualified_class_before(last - 1) : nullptr;
        if (!c && function) return as_special();  // of a namespace
        while (c && c->is_struct() && !c->sd->tmpl) c = c->sd->outer;
        if (!c || !c->is_struct()) return false;
    }
    if (toks_[last + 1].kind == Tok::Ident && toks_[last + 2].kind == Tok::Lt) return false;
    top_level();
    return true;
}
void PluginParser::ftlx_instantiate(Type* cls, u32 name, Type* fty) {
    Func* found = nullptr;
    for (Func* m : method_index(cls->sd)->by_name[name])
        if (m->method == name && !m->inst_of && m->const_method == last_const_qual_ && m->ref_qual == last_ref_qual_ && same_visible_params(m, fty)) found = m;
    if (!found) fatal(peek().loc(), "explicit instantiation of '{}' does not match any declaration in '{}'", interner().name(name), Types::display(cls));
    if (!ext().specials_.contains(found)) use(ftlx_instantiated(found));
    expect(Tok::Semi);
}
bool PluginParser::ftlx_instantiate(TemplateDef* m, const Vec<TArg>& args) {
    String key = targ_key(args);
    if (none_of(m->member_specs, [&](const auto& s) { return s.first == key; })) {
        Override at(pos_, pos_);
        if (Func* f = instantiate_func(m, args)) use(ftlx_instantiated(f));
    }
    skip_declaration();
    return true;
}
void PluginParser::ftlx_instantiate(u32 name) {
    TemplateDef* td = exchange(spec_td_, nullptr);
    Vec<TArg> args = std::move(spec_args_);
    spec_args_.clear();
    spec_pending_ = false;
    if (!td || args.empty()) fatal(peek().loc(), "explicit instantiation of '{}' does not match any declaration", interner().name(name));
    if (Func* f = instantiate_func(td, template_args(td, args))) use(ftlx_instantiated(f));
    expect(Tok::Semi);
}

}
}
