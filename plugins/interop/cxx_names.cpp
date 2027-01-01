// the names by which files know each other's C++ types, functions and variables.
// A name is put together from the declarations, never from the text of upstream's own names: those are numbered per file, and an
// unnamed namespace looks like any other in some of them. Each ext().put_* appends to r and returns false for what no other file
// can name: something in an unnamed namespace, static, a closure, local to a function that is itself private, or made from one.

namespace Ftl {
namespace {


bool PluginParser::ftlx_put_ns(u32 ns, String& r) {
    if (!ns) return true;
    if (!ftlx_put_ns(nss_[ns].parent, r)) return false;
    StringView n = interner().name(nss_[ns].sym);
    if (!nss_[ns].sym || n.starts_with("(")) {  // unnamed; at the end of its file it gets a name no identifier can have
        return false;
    }
    r += n, r += "::";
    return true;
}

// Something in a function: every file has the same one if every file has the function.
bool PluginParser::ftlx_put_local(Func* f, u32 name, u32 nth, String& r) {
    if (!f || !ftlx_everywhere(f) || !ftlx_put_func(f, r)) return false;
    r += "::", r += interner().name(name);
    if (nth) r += "#" + std::to_string(nth);
    return true;
}

bool PluginParser::ftlx_put_class(StructDef* sd, String& r) {
    static const u32 unnamed = interner().intern("__anon_struct");
    TemplateDef* td = sd->tmpl ? sd->tmpl : sd->spec_of;
    u32 name = td ? td->name : sd->name == unnamed ? sd->linkage_name : sd->name;
    if (sd->is_closure) return  false;
    if (!name) return false;
    if (sd->outer) {
        if (!ftlx_put_type(sd->outer, r)) return false;
        r += "::";
    } else if (sd->local_fn) {
        auto nth = local_disc_.find(sd);
        return ftlx_put_local(sd->local_fn, name, nth == local_disc_.end() ? 0 : nth->second, r);
    } else {
        if (!td && sd->local_class) return false;
        if (td ? td->runtime : !sd->user_class ) r += "std ";
        if (!ftlx_put_ns(sd->ns, r)) return false;
    }
    r += interner().name(name);
    return !td || ftlx_put_args(sd->primary_args.empty() ? sd->bindings : sd->primary_args, r);
}

bool PluginParser::ftlx_put_enum(const Type* t, const EnumDef& d, String& r) {
    if (d.lib) return r += "std ", r += d.key, !d.anon;
    auto it = ext().enums_.find(t);
    if (it == ext().enums_.end()) return false;
    const FtlxEnum& e = it->second;
    if (e.fn) return e.name && ftlx_put_local(e.fn, e.name, e.nth, r);
    if (e.owner ? !ftlx_put_class(e.owner, r) : !ftlx_put_ns(d.ns, r)) return false;
    if (e.owner) r += "::";
    r += interner().name(e.name);
    return e.name;  // (without a name it is private, as gcc has it)
}

bool PluginParser::ftlx_put_template(TemplateDef* td, String& r) {
    if (td->owner) {
        if (!ftlx_put_type(td->owner, r)) return false;
        r += "::";
    } else {
        if (td->runtime) r += "std ";
        if (!ftlx_put_ns(td->ns, r)) return false;
    }
    r += interner().name(td->name);
    return true;
}

bool PluginParser::ftlx_put_arg(const TArg& a, String& r) {
    if (Var* o = a.obj()) {
        if (a.ref) return r += '&', ftlx_put_var(o, r);
        // An object of a class: its bytes, and what its pointers point to.
        if (ftlx_has_words(o->ty) || !ftlx_put_type(o->ty, r)) return false;
        r += '{';
        for (u8 c : o->cdata()) r += "0123456789abcdef"[c >> 4], r += "0123456789abcdef"[c & 15];
        for (const Var::Reloc& x : o->crelocs()) {
            r += ':' + std::to_string(x.offset) + '=';
            auto fn = ext().fn_vars.find(x.target);
            if (!x.target || !(fn == ext().fn_vars.end() ? ftlx_put_var(x.target, r) : ftlx_put_func(func_by_id_[fn->second], r))) return false;
            r += '+' + std::to_string(x.addend);
        }
        r += '}';
        return true;
    }
    if (TemplateDef* t = a.tt()) return ftlx_put_template(t, r);
    if (Func* f = a.fn()) return r += '&', ftlx_put_func(f, r);
    if (a.vty) {
        if (!ftlx_put_type(a.vty, r)) return false;
        r += ':';
    }
    if (a.ty) return ftlx_put_type(a.ty, r);
    r += std::to_string(a.value);
    return true;
}
template <class Args> bool PluginParser::ftlx_put_args(const Args& args, String& r) {
    r += '<';
    bool first = true;
    for (const auto& x : args) {
        if (!exchange(first, false)) r += ',';
        if constexpr (requires { x.second; }) { if (!ftlx_put_arg(x.second, r)) return false; }
        else if (!ftlx_put_arg(x, r)) return false;
    }
    r += '>';
    return true;
}

bool PluginParser::ftlx_put_type(Type* t, String& r) {
    auto cv = [&](u8 q) { r += q & Type::cv_const ? "K" : "", r += q & Type::cv_volatile ? "V" : "", r += q ? " " : ""; };
    if (t->cv) cv(t->cv), t = t->unq;
    if (t->mem_of) {
        cv(t->pcv);
        if (!ftlx_put_type(t->mem_of, r)) return false;
        r += t->mref == 1 ? "::*&" : t->mref == 2 ? "::*&&" : "::*";
        Type plain = *t;
        plain.mem_of = nullptr;
        return ftlx_put_type(plain.kind == TypeKind::Long ? plain.base : &plain, r);
    }
    if (t->kind == TypeKind::Void && t->tmpl) return ftlx_put_template(t->tmpl, r);
    if (const EnumDef* d = t->is_enum ? enum_def(t) : nullptr) return ftlx_put_enum(t, *d, r);
    switch (t->vkind()) {
        case TypeKind::Ptr:
            if (t->nullp) return r += "nullptr_t", true;
            r += '*', cv(t->pcv);
            return ftlx_put_type(t->base, r);
        case TypeKind::Ref:
            if (!t->copy_in) r += t->rref ? "&&" : "&", cv(t->pcv);
            return ftlx_put_type(t->base, r);
        case TypeKind::Array:
            r += '[' + (ftlx_is_expr(t->count) ? ftlx_expr_key(t->count) : std::to_string(t->count)) + ']';
            return ftlx_put_type(t->base, r);
        case TypeKind::Func:
            r += '(';
            for (usize i = 0; i < t->params.size(); ++i)
                if (r += i ? "," : ""; !ftlx_put_type(Types::unqual(t->params[i]), r)) return false;
            r += t->variadic ? ",...)" : ")";
            r += t->nx ? "!" : "", r += t->fn_const ? "K" : "", r += t->fn_vol ? "V" : "", r += t->mref == 1 ? "&" : t->mref ? "&&" : "";
            return ftlx_put_type(t->base, r);
        case TypeKind::String: return r += "std string", true;
        case TypeKind::Struct:
            if (t->is_vector()) r += "std vector ";
            else if (is_function_wrapper(t)) r += move_only_wrappers_.contains(t->sd) ? "std move_only_function " : "std function ";
            else return ftlx_put_class(t->sd, r);
            return ftlx_put_type(t->base, r);
        case TypeKind::Dep: return ftlx_put_dep(t, r);
        case TypeKind::TParam:
            if (t->count >= 0) return ftlx_put_dep(t, r);
            r += '(';
            for (usize i = 0; i < t->params.size(); ++i)
                if (r += i ? "," : ""; !ftlx_put_type(t->params[i], r)) return false;
            r += ')';
            return true;
        case TypeKind::Long:
            if (t->ntv) {  // a value in a pack
                TArg a;
                a.value = t->count, a.vty = t->base, a.ref = t->nt_ref != 0;
                if (Func* f = t->nt_fn()) a.set_fn(f);
                else a.set_obj(t->nt_obj());
                return ftlx_put_arg(a, r);
            }
            [[fallthrough]];
        default: type_key_to(t, r); return true;  // (a built-in type)
    }
}

bool PluginParser::ftlx_put_func(Func* f, String& r) {
    static const u32 sym_main = interner().intern("main");
    StringView n = interner().name(f->name);
    if (f->link) return ftlx_put_func(f->link, r);
    if (f->dispatcher || f->fp_thunk || f->dispatch_of()) return false;
    if ((f->attrs & FnAttr::Internal) || (f->is_static && !f->cls)) return false;
    if (!f->cls && (f->extern_c || f->c_runtime || f->c_linkage == 1)) return r += "C ", r += n, true;
    if (!f->loc.line && !f->method && !f->inst_of) return false;  // (the compiler made it)
    if (f == prog_.main || (!f->cls && !f->ns && f->name == sym_main)) return false;
    if (f->cls) {
        if (!ftlx_put_type(f->cls, r)) return false;
        r += "::", r += conversion_fn(f) ? StringView("operator ") : f->is_ctor ? StringView("(new)") : interner().name(f->method);
    } else {
        if (f->runtime) r += "std ";
        if (!ftlx_put_ns(f->ns, r)) return false;
        String in = ns_prefix(f->ns);
        r += f->inst_of ? interner().name(f->inst_of->name) : n.starts_with(in) ? n.substr(in.size()) : n;
    }
    auto args = ext().inst_args_.find(f);
    if (args != ext().inst_args_.end()) {
        if (!ftlx_put_args(args->second, r)) return false;
    } else if (f->inst_of) {
        fatal(f->loc, "internal: the template arguments of '{}'", n);
    }
    r += '(';
    for (usize i = f->hidden; i < f->ty->params.size(); ++i)
        if (r += i > f->hidden ? "," : ""; !ftlx_put_type(Types::unqual(f->ty->params[i]), r)) return false;
    r += f->ty->variadic ? ",...)" : ")";
    r += f->const_method ? "K" : "", r += f->vol_method ? "V" : "", r += f->ref_qual == 1 ? "&" : f->ref_qual ? "&&" : "";
    return !(args != ext().inst_args_.end() || conversion_fn(f)) || ftlx_put_type(f->ty->base, r);
}

bool PluginParser::ftlx_put_var(Var* v, String& r) {
    if (auto it = ext().members_.find(v); it != ext().members_.end()) {
        if (!ftlx_put_class(it->second.first, r)) return false;
        r += "::", r += interner().name(it->second.second);
        return true;
    }
    if (auto it = ext().var_insts_.find(v); it != ext().var_insts_.end())
        return ftlx_put_template(it->second.first, r) && ftlx_put_args(it->second.second, r);
    if (ext().user_vars_.contains(v)) return r += "C ", r += interner().name(v->name), true;
    if (!ext().inline_vars_.contains(v)) return false;
    if (ext().std_vars_.contains(v)) r += "std ";
    else if (!ftlx_put_ns(ext().var_ns_[v], r)) return false;
    r += interner().name(v->name);
    return true;
}

// What upstream does not keep: called where it makes these.
void PluginParser::ftlx_note_enum(const Type* t, StructDef* owner, u32 name) {
    if (fn_ || (owner && (owner->local_class || owner->local_fn || owner->local_id))) ext().local_enums.insert(t);
    if (!Plugin::class_tables) return;
    FtlxEnum e{owner, owner ? nullptr : fn_, name, 0};
    if (e.fn)
        for (const auto& [u, o] : ext().enums_) e.nth += o.fn == e.fn && o.name == name;
    ext().enums_[t] = e;
}
void PluginParser::ftlx_note_typedef(const Type* t, u32 name) {
    if (auto it = t->is_enum ? ext().enums_.find(t) : ext().enums_.end(); it != ext().enums_.end() && !it->second.name) it->second.name = name;
}
void PluginParser::ftlx_note_inst(const Func* f, const Vec<TArg>& args) {
    if (Plugin::class_tables) ext().inst_args_[f] = args;
}
void PluginParser::ftlx_note_member(const Var* v, StructDef* sd, u32 name) {
    if (Plugin::class_tables) ext().members_[v] = {sd, name};
}
void PluginParser::ftlx_note_var_inst(const Var* v, TemplateDef* td, const Vec<TArg>& args) {
    if (!Plugin::class_tables || (in_runtime() ) || td->is_static) return;
    for (usize k = td->pos; !td->owner && k-- > 0 && (toks_[k].kind == Tok::KwConstexpr || toks_[k].kind == Tok::KwInline || toks_[k].kind == Tok::KwStatic);)
        if (toks_[k].kind == Tok::KwStatic) return;
    ext().var_insts_[v] = {td, args};
}

// An instance of a template: a function's, a variable's, or (neither) that of the constant asked for; it becomes a variable if its address is taken.
void PluginParser::ftlx_note_instance(const Func* f, const Var* v, TemplateDef* td, const Vec<TArg>& args) {
    if (f) ftlx_note_inst(f, args);
    else if (!v) ext().constant_of_ = {td, args};
    else if (td) ftlx_note_var_inst(v, td, args);
    else ftlx_note_var_inst(v, ext().constant_of_.first, ext().constant_of_.second);
}

bool PluginParser::ftlx_has_words(Type* t) {
    t = Types::unqual(t);
    while (t->kind == TypeKind::Array && t->base) t = Types::unqual(t->base);
    if (!t->is_struct() || !t->sd->complete || t->sd->is_union) return false;
    if (t->sd->polymorphic) return true;
    if (auto it = ext().words_.find(t->sd); it != ext().words_.end()) return it->second;
    ext().words_[t->sd] = false;
    bool r = any_of(t->sd->bases, [&](const BaseSpec& b) { return ftlx_has_words(b.ty); })
          || any_of(t->sd->fields, [&](const Field& f) { return f.ty && ftlx_has_words(f.ty); });
    return ext().words_[t->sd] = r;
}

// In the declaration of a function template: a type or value of its parameters. (Everything upstream's pattern doesn't keep exactly returns false.)
bool PluginParser::ftlx_put_dep(Type* t, String& r) {
    if (t->kind == TypeKind::TParam) return r += t->pack ? "(T" : "(t", r += std::to_string(t->count), r += ')', true;
    if (ftlx_is_expr(t->count)) return r += ftlx_expr_key(t->count), true;
    if (const DepNode* n = t->dep(); n && n->op == DepOp::Member)
        return r += "typename ", ftlx_put_type(n->qual, r) && (r += "::", r += interner().name(n->sym), true);
    if (!t->tmpl) return t->count == pattern_pack_marker && !t->params.empty() && (r += "... ", ftlx_put_type(t->params[0], r));
    if (t->tmpl->ttp_index >= 0) r += "(t" + std::to_string(t->tmpl->ttp_index) + ')';
    else if (!ftlx_put_template(t->tmpl, r)) return false;
    r += '<';
    for (Type* p : t->params)
        if (p->kind == TypeKind::Void && p->copy_in) r += "(v" + (ftlx_is_expr(p->count) ? ftlx_expr_key(p->count) : std::to_string(p->count)) + "),";
        else if (!ftlx_put_type(p, r)) return false;
        else r += ',';
    return r += '>', true;
}

}
}
