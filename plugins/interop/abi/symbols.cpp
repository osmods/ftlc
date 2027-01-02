// The symbols g++ and clang give C++ functions and variables (the Itanium C++ ABI, 5.1).
// Like the names in names/names.cpp they are made from the declarations; those also serve as keys for what was written
// before and is now only S_, S0_, ... Each ext().gnu_* appends to o.r and returns false for what has no such name
// (yet): then ftlc's own name is used, which no other compiler knows.
namespace Ftl {
namespace {

static bool substitute_seen(PluginParser::GnuSymbol& o, const String& key) {
    for (usize i = 0; i < o.seen.size(); ++i) {
        if (o.seen[i] != key) continue;
        o.r += 'S';
        if (i) {
            String n;
            for (usize k = i - 1; n.empty() || k; k /= 36)
                n.insert(n.begin(), "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"[k % 36]);
            o.r += n;
        }
        return o.r += '_', true;
    }
    return false;
}
static void word_to(PluginParser::GnuSymbol& o, StringView n) { o.r += std::to_string(n.size()), o.r += n; }

// A namespace or class as what a name stands in.
bool PluginParser::gnu_ns(u32 ns, GnuSymbol& o) {
    if (!ns) return true;
    StringView n = interner().name(nss_[ns].sym);
    if (!nss_[ns].sym || n.starts_with("(")) return false;
    if (!nss_[ns].parent && n == "std") return o.r += "St", true;
    if (auto tag = ext().ns_tags_.find(ns); tag != ext().ns_tags_.end() && !contains(o.tags, tag->second))
        o.tags.push_back(tag->second);
    String key;
    if (!put_ns(ns, key)) return false;
    if (substitute_seen(o, key)) return true;
    if (!gnu_ns(nss_[ns].parent, o)) return false;
    word_to(o, n);
    return o.seen.push_back(key), true;
}
bool PluginParser::gnu_scope(StructDef* outer, u32 ns, GnuSymbol& o) {
    return outer ? gnu_class_name(outer, o) : gnu_ns(ns, o);
}
// In a namespace other than std or in a class: such a name stands between N and E.
bool PluginParser::gnu_nested(StructDef* outer, u32 ns) const {
    return outer || (ns && (nss_[ns].parent || interner().name(nss_[ns].sym) != "std"));
}

// The names of std that have an abbreviation (they don't count among those seen).
static const char* gnu_std_template(u32 ns, StringView n) {
    return ns != Plugin::library.std_ns ? nullptr : n == "allocator" ? "Sa" : n == "basic_string" ? "Sb" : nullptr;
}
const char* PluginParser::gnu_std_class(StructDef* sd) {
    const TemplateDef* td = sd->tmpl ? sd->tmpl : sd->spec_of;
    static constexpr const char* names[][2] = {
        {"basic_istream", "Si"}, {"basic_ostream", "So"}, {"basic_iostream", "Sd"}, {"basic_string", "Ss"}};
    const auto name = std::ranges::find_if(names, [&](const auto& x) { return interner().name(td->name) == x[0]; });
    const auto args = [](StructDef* s) {
        return s->primary_args.empty() ? s->bindings.size() : s->primary_args.size();
    };
    const auto arg = [](StructDef* s, usize i) {
        return s->primary_args.empty() ? s->bindings[i].second.ty : s->primary_args[i].second.ty;
    };
    if (name == std::end(names) || args(sd) != (name == std::end(names) - 1 ? 3 : 2)) return nullptr;
    auto plain_char = [](const Type* t) { return t && t->kind == TypeKind::Char && !t->cv && !t->alt && !t->chr; };
    auto of_char = [&](const Type* t, StringView n) {
        TemplateDef* a = t && t->is_struct() && !t->cv ? t->sd->tmpl ? t->sd->tmpl : t->sd->spec_of : nullptr;
        return a && t->sd->ns == Plugin::library.std_ns && interner().name(a->name) == n && args(t->sd) == 1
            && plain_char(arg(t->sd, 0));
    };
    if (!plain_char(arg(sd, 0)) || !of_char(arg(sd, 1), "char_traits")
        || (args(sd) == 3 && !of_char(arg(sd, 2), "allocator")))
        return nullptr;
    return (*name)[1];
}

// A class without N and E.
bool PluginParser::gnu_class_name(StructDef* sd, GnuSymbol& o) {
    static const u32 unnamed = interner().intern("__anon_struct");
    TemplateDef* td = sd->tmpl ? sd->tmpl : sd->spec_of;
    const u32 name = td ? td->name : sd->name == unnamed ? sd->linkage_name : sd->name;
    // One that is only declared isn't marked.
    if (!name || sd->is_closure || sd->local_fn || sd->local_class ||
        (td ? td->runtime : !sd->user_class && (sd->complete || interner().name(name).starts_with("__ftl"))))
        return false;
    if (td && sd->ns == Plugin::library.std_ns && !sd->outer)
        if (const char* s = gnu_std_class(sd)) return o.r += s, true;
    String tag;
    if (const u32 own = class_tag(sd, td)) {
        const StringView s = interner().name(own - 1);
        tag = "B" + std::to_string(s.size()) + String(s);
        if (!contains(o.tags, own - 1)) o.tags.push_back(own - 1);
    }
    String key;
    if (!put_class(sd, key)) return false;
    if (substitute_seen(o, key)) return true;
    const StringView n = interner().name(name);
    StructDef* const outer = sd->outer ? sd->outer->sd : nullptr;
    if (!td) {
        if (!gnu_scope(outer, sd->ns, o)) return false;
        word_to(o, n), o.r += tag;
    } else {
        String of = "template ";
        if (outer ? !put_class(outer, of) : !put_ns(sd->ns, of)) return false;
        of += "::", of += n;
        if (const char* s = outer ? nullptr : gnu_std_template(sd->ns, n)) {
            o.r += s;
        } else if (!substitute_seen(o, of)) {
            if (!gnu_scope(outer, sd->ns, o)) return false;
            word_to(o, n), o.r += tag;
            o.seen.push_back(of);
        }
        if (!gnu_args(sd->primary_args.empty() ? sd->bindings : sd->primary_args, o)) return false;
    }
    return o.seen.push_back(key), true;
}
bool PluginParser::gnu_class(StructDef* sd, GnuSymbol& o) {
    String key;
    if (!put_class(sd, key)) return false;
    if (std::ranges::contains(o.seen, key) || !gnu_nested(sd->outer ? sd->outer->sd : nullptr, sd->ns))
        return gnu_class_name(sd, o);
    o.r += 'N';
    return gnu_class_name(sd, o) && (o.r += 'E', true);
}
bool PluginParser::gnu_enum(const Type* t, const EnumDef& d, GnuSymbol& o) {
    auto it = ext().enums_.find(t);
    if (d.lib || it == ext().enums_.end() || it->second.fn || !it->second.name) return false;
    const EnumPlace& e = it->second;
    String key;
    if (!put_enum_name(t, d, key)) return false;
    if (substitute_seen(o, key)) return true;
    const bool nested = gnu_nested(e.owner, d.ns);
    if (nested) o.r += 'N';
    if (!gnu_scope(e.owner, d.ns, o)) return false;
    word_to(o, interner().name(e.name));
    if (nested) o.r += 'E';
    return o.seen.push_back(key), true;
}

static void param_to(PluginParser::GnuSymbol& o, i64 i) {
    o.r += 'T', o.r += i ? std::to_string(i - 1) : String(), o.r += '_';
}
template <class Args> bool PluginParser::gnu_args(const Args& args, GnuSymbol& o, const TemplateSignature* s) {
    o.r += 'I';
    usize i = 0;
    for (const auto& x : args) {
        if (const i64 c = s && i < s->of_param.size() ? s->of_param[i] : 0; c && !gnu_expr(c, o)) return false;
        ++i;
        const TArg* a;
        if constexpr (requires { x.second; }) a = &x.second;
        else a = &x;
        if (!gnu_arg(*a, o)) return false;
    }
    if (s && s->head && (o.r += 'Q', !gnu_expr(s->head, o))) return false;
    return o.r += 'E', true;
}
bool PluginParser::gnu_arg(const TArg& a, GnuSymbol& o) {
    if (TemplateDef* t = a.tt()) {
        GnuSymbol whole{"", o.seen, o.tags};
        if (!gnu_template(t, whole)) return false;
        const bool nested = whole.seen.size() != o.seen.size() && gnu_nested(t->owner ? t->owner->sd : nullptr, t->ns);
        o.r += nested ? "N" + whole.r + "E" : whole.r;
        return o.seen = std::move(whole.seen), o.tags = std::move(whole.tags), true;
    }
    if (a.obj() || a.fn()) return false;
    if (!a.ty && a.vph) {
        if (a.vph != 1 || (!is_value_param(a.value) && !is_expr(a.value))) return false;
        o.r += 'X';
        if (is_value_param(a.value)) param_to(o, i64(value_param_index(a.value)));
        else if (!gnu_expr(a.value, o)) return false;
        return o.r += 'E', true;
    }
    if (a.ty && a.ty->kind == TypeKind::TParam && a.ty->count < 0) {
        if (!a.ty->pack) return false;
        o.r += 'J';
        for (Type* e : a.ty->params) {
            if (!e->ntv) {
                if (!gnu_symbol_type(e, o)) return false;
                continue;
            }
            TArg v;
            v.value = e->count, v.vty = e->base;
            if (e->nt_ref || e->nt_fn() || e->nt_obj() || !gnu_arg(v, o)) return false;
        }
        return o.r += 'E', true;
    }
    if (a.ty) return gnu_symbol_type(a.ty, o);
    Type* t = a.vty ? Types::unqual(a.vty) : int_type;  // (FTLC leaves int out)
    if (!t->is_integer() && !t->is_enum) return false;
    o.r += 'L';
    if (!gnu_symbol_type(t, o)) return false;
    if (t->is_unsigned())
        o.r += std::to_string(t->size < 8 ? u64(a.value) & ((u64{1} << 8 * t->size) - 1) : u64(a.value));
    else o.r += a.value < 0 ? "n" + std::to_string(0 - u64(a.value)) : std::to_string(a.value);
    return o.r += 'E', true;
}

// The name of a class template, without N and E.
bool PluginParser::gnu_template(TemplateDef* td, GnuSymbol& o) {
    StructDef* const outer = td->owner ? td->owner->sd : nullptr;
    String of = "template ";
    if (td->runtime || !td->is_class || (outer ? !put_class(outer, of) : !put_ns(td->ns, of))) return false;
    const StringView n = interner().name(td->name);
    of += "::", of += n;
    if (const char* s = outer ? nullptr : gnu_std_template(td->ns, n)) return o.r += s, true;
    if (substitute_seen(o, of)) return true;
    if (!gnu_scope(outer, td->ns, o)) return false;
    return word_to(o, n), o.seen.push_back(of), true;
}

bool PluginParser::gnu_dep(Type* t, GnuSymbol& o) {
    String key;
    if (!put_dep(t, key)) return false;
    if (substitute_seen(o, key)) return true;
    const DepNode* const member = t->kind == TypeKind::Dep ? t->dep() : nullptr;
    TemplateDef* const td = t->kind == TypeKind::Dep ? t->tmpl : nullptr;
    const bool nested = member || (td && td->ttp_index < 0 && gnu_nested(td->owner ? td->owner->sd : nullptr, td->ns));
    if (nested) o.r += 'N';
    return gnu_dep_name(t, key, o) && (o.r += nested ? "E" : "", true);
}
// The same without N and E, as what a member stands in.
bool PluginParser::gnu_dep_name(Type* t, const String& key, GnuSymbol& o) {
    if (const DepNode* n = t->kind == TypeKind::Dep ? t->dep() : nullptr) {
        String of;
        if (!put_type(n->qual, of)) return false;
        // (clang writes T::in in full in T::in::type, and doesn't count it)
        const bool in_full = Ftlx::apple && n->qual->kind == TypeKind::Dep && n->qual->dep();
        if (in_full ? !gnu_dep_name(n->qual, "", o) : !substitute_seen(o, of) && !gnu_dep_name(n->qual, of, o)) return false;
        word_to(o, interner().name(n->sym));
        if (!key.empty()) o.seen.push_back(key);
        return true;
    }
    if (t->kind == TypeKind::Dep && is_expr(t->count))
        return gnu_expr(t->count, o) && (key == "Da" || key == "Dc" || (o.seen.push_back(key), true));
    if (t->kind == TypeKind::TParam) return param_to(o, t->count), o.seen.push_back(key), true;
    if (!t->tmpl) {
        // Its parameter pack is one inside: only the whole is an expansion.
        o.r += "Dp";
        Override in(ext().gnu_expands_, true);
        return gnu_symbol_type(t->params[0], o) && (o.seen.push_back(key), true);
    }
    TemplateDef* const td = t->tmpl;
    if (td->runtime || (td->ttp_index < 0 && !td->is_class)) return false;
    const bool pack = td->ttp_index < 0 && !td->params.empty() && td->params.back().is_pack;
    if (td->ttp_index < 0 && !pack && t->params.size() != td->params.size()) return false;
    if (td->ttp_index >= 0) {
        const String name = "(t" + std::to_string(td->ttp_index) + ')';
        if (!substitute_seen(o, name)) param_to(o, td->ttp_index), o.seen.push_back(name);
    } else {
        if (!gnu_template(td, o)) return false;
    }
    o.r += 'I';
    const usize packs = pack ? td->params.size() - 1 : SIZE_MAX;
    for (usize i = 0; i < t->params.size(); ++i) {
        Type* p = t->params[i];
        if (i == packs) o.r += 'J';
        if (p->kind == TypeKind::Void && p->copy_in) {
            TArg v;
            v.value = p->count, v.vph = p->vph;
            v.vty = p->base;
            if (p->vph > 1 || p->nt_ref || p->nt_fn() || p->nt_obj() || !gnu_arg(v, o)) return false;
        } else if (p->ntv && p->kind != TypeKind::TParam) {
            TArg v;
            v.value = p->count, v.vty = p->base;
            if (p->vph || p->nt_ref || p->nt_fn() || p->nt_obj() || !gnu_arg(v, o)) return false;
        } else if (p->ntv || (p->kind == TypeKind::Void && p->tmpl) || !gnu_symbol_type(p, o)) {
            return false;
        }
    }
    if (pack && t->params.size() < td->params.size()) o.r += 'J';
    o.r += pack ? "EE" : "E";
    return o.seen.push_back(key), true;
}
// The declaration of f's template, with its parameters.
const PluginParser::TemplateSignature* PluginParser::gnu_pattern(const Func* f) {
    TemplateDef* td = f->inst_of;
    return td && !td->lambda_sig && !f->xobj ? template_signature(td) : nullptr;
}

bool PluginParser::gnu_symbol_type(Type* t, GnuSymbol& o) {
    String key;
    // P... with a pack somewhere in P
    if (ext().gnu_in_pattern_ && !ext().gnu_expands_ && is_pack_param(find_pack(t))
        && !(t->kind == TypeKind::Dep && !t->tmpl)) {
        if (!put_type(t, key)) return false;
        key = "... " + key;
        if (substitute_seen(o, key)) return true;
        o.r += "Dp";
        Override in(ext().gnu_expands_, true);
        return gnu_symbol_type(t, o) && (o.seen.push_back(key), true);
    }
    if ((t->kind == TypeKind::TParam || t->kind == TypeKind::Dep) && !t->cv && !t->mem_of) return gnu_dep(t, o);
    if (t->kind == TypeKind::Ref && t->copy_in)
        return gnu_symbol_type(Types::unqual(t->base), o);  // (a class handed over by value)
    if (t->vkind() == TypeKind::Struct && !t->cv && !t->mem_of) {
        if (is_function_wrapper(t) || t->is_vector()) return false;
        if (t->sd->user_class || t->sd->tmpl || t->sd->spec_of
            || (!t->sd->complete && !interner().name(t->sd->name).starts_with("__ftl")))
            return gnu_class(t->sd, o);
        if (is_cplx(t)) {
            if (!put_type(t, key)) key = "complex " + mangle_plain(t);
            if (substitute_seen(o, key)) return true;
            return o.r += 'C', gnu_symbol_type(cplx_part(t), o) && (o.seen.push_back(key), true);
        }
        String m = mangle_plain(t);  // (__int128, long double, _Float16, ...)
        if (m != "n" && m != "o" && m != "e" && m != "DF128_" && m != "DF16_" && m != "DF16b") return false;
        return o.r += Plugin::float128.own && t->sd == Plugin::float128.own->sd ? "g" : m, true;
    }
    if (!t->cv && !t->mem_of && t->is_float() && (t->size == 16 || (Ftlx::apple && t->kind == TypeKind::Double && t->alt == 1)))
        return o.r += 'e', true;  // (long double on ARM64)
    if (!t->cv && !t->mem_of && t->alt
        && (t->kind == TypeKind::Float
            || (t->kind == TypeKind::Double && t->alt != 1)))  // (_Float32, _Float64, _Float32x)
        return o.r += t->kind == TypeKind::Float ? "DF32_" : t->alt == 2 ? "DF64_" : "DF32x", true;
    if (!t->cv && !t->mem_of && t->is_enum)
        if (const EnumDef* d = enum_def(t)) return gnu_enum(t, *d, o);
    auto done = [&] { return o.seen.push_back(key), true; };
    auto quals = [&](u8 q) { o.r += q & Type::cv_volatile ? "V" : "", o.r += q & Type::cv_const ? "K" : ""; };
    auto function = [&](const Type* f, u8 q, u8 ref, usize first) {
        quals(q);
        o.r += f->nx ? "DoF" : "F";
        if (!gnu_symbol_type(f->base, o)) return false;
        for (usize i = first; i < f->params.size(); ++i)
            if (!gnu_symbol_type(Types::unqual(f->params[i]), o)) return false;
        o.r += f->variadic ? "z" : f->params.size() <= first ? "v" : "", o.r += ref == 1 ? "R" : ref ? "O" : "";
        return o.r += 'E', true;
    };
    if (!put_type(t, key)) return false;
    if (t->cv) {
        if (substitute_seen(o, key)) return true;
        quals(t->cv);
        return gnu_symbol_type(t->unq, o) && done();
    }
    if (t->mem_of) {
        if (t->nullp) return false;
        if (substitute_seen(o, key)) return true;
        o.r += 'M';
        if (!gnu_symbol_type(t->mem_of, o)) return false;
        if (t->kind != TypeKind::Ptr) return gnu_symbol_type(t->base, o) && done();
        if (!function(t->base, t->pcv, t->mref, 1)) return false;
        o.seen.push_back("of " + key);  // (never one with an ordinary function's type, nor with that of another class)
        return done();
    }
    switch (t->vkind()) {
        case TypeKind::Ptr:
            if (t->nullp) return o.r += "Dn", true;
            [[fallthrough]];
        case TypeKind::Ref: {
            if (substitute_seen(o, key)) return true;
            if (const Type* to = Types::pointee(t); to->is_struct())
                if (auto it = ext().block_functions_.find(to->sd); it != ext().block_functions_.end())
                    return o.r += "U13block_pointer", gnu_symbol_type(it->second, o) && done();
            o.r += t->kind == TypeKind::Ptr ? 'P' : t->rref ? 'O' : 'R';
            return gnu_symbol_type(Types::pointee(t), o) && done();
        }
        case TypeKind::Array:
            if (substitute_seen(o, key)) return true;
            o.r += 'A';
            if (is_value_param(t->count)) param_to(o, i64(value_param_index(t->count)));
            else if (is_expr(t->count)) {
                if (!gnu_expr(t->count, o)) return false;
            } else if (ext().gnu_in_pattern_ && t->count == 1)
                return false;  // (FTLC's mark for a count it doesn't know, too)
            else if (t->count != Type::unknown_count) o.r += std::to_string(t->count);
            o.r += '_';
            return gnu_symbol_type(t->base, o) && done();
        case TypeKind::Func:
            if (substitute_seen(o, key)) return true;
            return function(t, u8((t->fn_const ? Type::cv_const : 0) | (t->fn_vol ? Type::cv_volatile : 0)), t->mref, 0)
                && done();
        case TypeKind::Void:
        case TypeKind::Bool:
        case TypeKind::Char:
        case TypeKind::UChar:
        case TypeKind::Short:
        case TypeKind::UShort:
        case TypeKind::Int:
        case TypeKind::UInt: case TypeKind::Long: case TypeKind::ULong: case TypeKind::Float: case TypeKind::Double:
            if (t->bitw || t->atomic || (t->kind == TypeKind::Void && t->tmpl)) return false;
            return o.r += mangle_plain(t), true;
        default: return false;
    }
}

// The name of f without what it stands in.
bool PluginParser::gnu_own_name(Func* f, char part, GnuSymbol& o) {
    if (f->is_ctor || (f->cls && f->method == S_dtor)) return o.r += f->is_ctor ? 'C' : 'D', o.r += part, true;
    if (conversion_fn(f))
        return o.r += "cv", gnu_symbol_type(ext().gnu_in_pattern_ ? ext().gnu_in_pattern_->base : f->ty->base, o);
    StringView n = interner().name(f->cls ? f->method : f->inst_of ? f->inst_of->name : f->name);
    if (!f->cls)
        if (String in = ns_prefix(f->ns); n.starts_with(in)) n = n.substr(in.size());
    if (!n.starts_with("operator") || (n.size() > 8 && (std::isalnum(u8(n[8])) || n[8] == '_' || n[8] == '$')))
        return word_to(o, n), !n.empty();
    String op;
    for (char c : n.substr(8))
        if (c != ' ') op += c;
    if (op.starts_with("\"\"")) return o.r += "li", word_to(o, StringView(op).substr(2)), true;
    const usize count = f->ty->params.size() - f->hidden + (f->cls && !f->is_static);
    static const struct { StringView op, one, two;
    } ops[] = {
        {"+", "ps", "pl"},
        {"-", "ng", "mi"},
        {"*", "de", "ml"},
        {"&", "ad", "an"},
        {"/", "", "dv"},
        {"%", "", "rm"},
        {"|", "", "or"},
        {"^", "", "eo"},
        {"~", "co", ""},
        {"!", "nt", ""},
        {"=", "", "aS"},
        {"+=", "", "pL"},
        {"-=", "", "mI"},
        {"*=", "", "mL"},
        {"/=", "", "dV"},
        {"%=", "", "rM"},
        {"&=", "", "aN"},
        {"|=", "", "oR"},
        {"^=", "", "eO"},
        {"<<", "", "ls"},
        {">>", "", "rs"},
        {"<<=", "", "lS"},
        {">>=", "", "rS"},
        {"==", "", "eq"},
        {"!=", "", "ne"},
        {"<", "", "lt"},
        {">", "", "gt"},
        {"<=", "", "le"},
        {">=", "", "ge"},
        {"<=>", "", "ss"},
        {"&&", "", "aa"},
        {"||", "", "oo"},
        {"++", "pp", "pp"},
        {"--", "mm", "mm"},
        {",", "", "cm"},
        {"->*", "", "pm"},
        {"->", "pt", ""},
        {"new", "nw", "nw"},
        {"new[]", "na", "na"},
        {"delete", "dl", "dl"},
        {"delete[]", "da", "da"},
        {"co_await", "aw", ""},
    };
    if (op == "()" || op == "[]") return o.r += op == "()" ? "cl" : "ix", true;
    for (const auto& x : ops)
        if (x.op == op)
            return o.r +=
                   count == 1 || op == "new" || op == "new[]" || op == "delete" || op == "delete[]" ? x.one : x.two,
                   true;
    return false;
}

// The tag of a class or of its template: symbol + 1.
u32 PluginParser::class_tag(StructDef* sd, TemplateDef* td) {
    if (auto it = ext().class_tags_.find(sd); it != ext().class_tags_.end()) return it->second + 1;
    if (!td || lx_.attrs.empty() || td->pos + 1 >= toks_.size() || toks_[td->pos + 1].sym != td->name) return 0;
    auto it = std::ranges::lower_bound(lx_.attrs, td->pos + 1, {}, &LexResult::AttrRec::at);
    for (; it != lx_.attrs.end() && it->at == td->pos + 1; ++it)
        if (it->cls && it->plugin) return it->plugin;
    return 0;
}
// The word abi_tag of an attribute stands at AT: the symbol of its name + 1.
u32 PluginParser::abi_tag(const LexResult& lx, usize at) {
    const auto& t = lx.tokens;
    if (at + 3 >= t.size() || t[at + 1].kind != Tok::LParen || t[at + 2].kind != Tok::StrLit
        || t[at + 3].kind != Tok::RParen)
        fatal(t[at].loc(), "abi_tag is supported with one name");
    return interner().intern(lx.strings[t[at + 2].str]) + 1;
}
// abi_tag: g++ writes the tags a declaration has itself, and those of its type (a function's return type) that nothing
// else in the name shows: std::string f() is _Z1fB5cxx11v.
String PluginParser::gnu_tags(Type* of, StructDef* outer, u32 ns, const Func* f) {
    Vec<u32> tags;
    if (auto own = f ? ext().fn_tags_.find(f) : ext().fn_tags_.end(); own != ext().fn_tags_.end())
        tags.push_back(own->second);
    if (GnuSymbol t{"", {}, {}}; of && !ext().ns_tags_.empty() && gnu_symbol_type(of, t) && !t.tags.empty()) {
        GnuSymbol rest{"", {}, {}};
        gnu_scope(outer, ns, rest);
        if (f)
            for (usize i = f->hidden; i < f->ty->params.size(); ++i)
                gnu_symbol_type(Types::unqual(f->ty->params[i]), rest);
        for (u32 x : t.tags)
            if (!contains(rest.tags, x) && !contains(tags, x)) tags.push_back(x);
    }
    std::ranges::sort(tags, {}, [](u32 x) { return interner().name(x); });
    String r;
    for (u32 x : tags) r += 'B', r += std::to_string(interner().name(x).size()), r += interner().name(x);
    return r;
}
String PluginParser::gnu_symbol(Func* f, char part) {
    while (f->link) f = f->link;
    if (f->dispatcher || f->fp_thunk || f->dispatch_of() || f->runtime || c_named(f) || (f->attrs & FnAttr::Internal) ||
        (!f->cls && (f->is_static || (f->inst_of && f->inst_of->is_static))))
        return "";
    if ((!f->loc.line && !f->method) || f == prog_.main) return "";
    if (const auto label = ext().labels_.find(f); label != ext().labels_.end())
        return String(interner().name(label->second));
    if (f->extern_c && f->ns && !f->cls) {  // (a C function declared inside a namespace)
        StringView n = interner().name(f->name);
        if (const String in = ns_prefix(f->ns); n.starts_with(in)) n = n.substr(in.size());
        return String(n);
    }
    // An instance of a function template: its name has the arguments, and then the types as the template declares them,
    // with the return type.
    const auto inst = ext().inst_args_.find(f);
    const bool of_template = inst != ext().inst_args_.end();
    const TemplateSignature* const signature = of_template ? gnu_pattern(f) : nullptr;
    Type* const pattern = signature ? signature->type : nullptr;
    if (of_template != !!pattern || (f->inst_of && !of_template)) return "";
    Override in_pattern(ext().gnu_in_pattern_, pattern);
    GnuSymbol o{"_Z", {}};
    const bool nested = gnu_nested(f->cls ? f->cls->sd : nullptr, f->ns);
    auto name = [&] {
        const bool typed = !of_template && !f->is_ctor && !conversion_fn(f) && f->method != S_dtor;
        if (!gnu_own_name(f, part, o)) return false;
        o.r += gnu_tags(typed ? f->ty->base : nullptr, f->cls ? f->cls->sd : nullptr, f->ns, f);
        if (!of_template) return true;
        String of = "function template";
        return o.seen.push_back(of), gnu_args(inst->second, o, nested ? nullptr : signature);
    };
    if (nested) {
        o.r += 'N';
        o.r += f->vol_method ? "V" : "", o.r += f->const_method ? "K" : "",
            o.r += f->ref_qual == 1 ? "R"
            : f->ref_qual           ? "O"
                                    : "";
        if (!(f->cls ? f->cls->is_struct() && gnu_class_name(f->cls->sd, o) : gnu_ns(f->ns, o)) || !name()) return "";
        o.r += 'E';
    } else if (!gnu_ns(f->ns, o) || !name()) {
        return "";
    }
    if (of_template) {
        if (!f->is_ctor && !conversion_fn(f) && !gnu_symbol_type(pattern->base, o)) return "";
        for (Type* p : pattern->params)
            if (!gnu_symbol_type(Types::unqual(p), o)) return "";
        o.r += pattern->variadic ? "z" : pattern->params.empty() ? "v" : "";
        return !signature->trailing || (o.r += 'Q', gnu_expr(signature->trailing, o)) ? o.r : "";
    }
    for (usize i = f->hidden; i < f->ty->params.size(); ++i)
        if (!gnu_symbol_type(Types::unqual(f->ty->params[i]), o)) return "";
    if (f->ty->variadic) o.r += 'z';
    else if (f->hidden >= f->ty->params.size()) o.r += 'v';
    return o.r;
}
// The other name of a constructor or destructor: one function is both, unless the class has virtual bases.
String PluginParser::gnu_twin(Func* f) {
    return Ftlx::itanium && cxx() && f->cls && (f->is_ctor || f->method == S_dtor) ? gnu_symbol(f, '2') : String();
}
// With virtual bases they are two: the one for a part of an object gets the address of its tables (g++'s VTT) as an
// argument after 'this' and leaves the virtual bases alone. Inside ftlc's code one function is both and gets that in
// two variables (gnu_enter, gnu_pass).
bool PluginParser::is_split(const Func* f) const {
    return Ftlx::itanium && f->cls && f->cls->is_struct() && (f->is_ctor || f->method == S_dtor)
        && !f->cls->sd->vbases.empty();
}
Expr* PluginParser::call_with_args(Func* to, const Vec<Expr*>& args) {
    Expr* c = mk(ExprKind::Call, to->ty->base, SrcLoc{});
    c->fn = to;
    for (Expr* a : args) c->args().push_back(a);
    return c;
}
Func* PluginParser::gnu_part(Func* f) {
    SrcLoc loc{};
    Vec<Type*> ps(f->ty->params.begin(), f->ty->params.end());
    ps.insert(ps.begin() + 1, long_type);
    Func* h = internal_func(interner().intern("__ftlx_part<" + gnu_symbol(f, '2') + ">"), void_type, ps);
    h->hidden = 1;
    ext().gives_this.insert(h), ext().two_in_one.insert(gnu_symbol(f));
    Override in_h(fn_, h);
    Vec<Expr*> args;
    for (usize i = 0; i < h->params.size(); ++i)
        if (i != 1) args.push_back(var_node(h->params[i], h->params[i]->ty, loc));
    use(f);
    h->body = block_of({expr_stmt(assign(var_ref(vtt_next(), loc), var_ref(h->params[1], loc)), loc),
                           expr_stmt(assign(var_ref(vb_skip_flag_var(), loc), int_lit(1, int_type)), loc),
                           expr_stmt(call_with_args(f, args), loc)},
        loc);
    use(h);
    return h;
}
// f is another file's: a call of the one that is asked for.
void PluginParser::gnu_import_split(Func* f) {
    SrcLoc loc{};
    const String whole = gnu_symbol(f), part = gnu_symbol(f, '2');
    Vec<Type*> ps(f->ty->params.begin(), f->ty->params.end());
    Func* one = internal_func(interner().intern("__ftlx_import<" + whole + ">"), void_type, ps);
    ps.insert(ps.begin() + 1, long_type);
    Func* two = internal_func(interner().intern("__ftlx_import<" + part + ">"), void_type, ps);
    f->params.clear();
    for (Type* t : f->ty->params) f->params.push_back(new_var(0, t));
    f->locals = f->params, f->lazy = nullptr;
    const bool abstract = first_pure(f->cls) != nullptr;  // (clang makes no whole-object constructor of such a class)
    for (Func* x : {one, two}) {
        x->hidden = 1, x->is_noexcept = f->is_noexcept;
        if (x == two || !abstract) use(x), import_function(x, x == one ? whole : part);
    }
    Override in_f(fn_, f);
    auto args = [&](bool vtt) {
        Vec<Expr*> r;
        for (Var* p : f->params) {
            r.push_back(var_node(p, p->ty, loc));
            if (vtt && r.size() == 1) r.push_back(var_ref(vtt_next(), loc));
        }
        return r;
    };
    Stmt* s = mk_stmt(StmtKind::If, loc);
    s->expr = bin(ExprKind::Ne, int_type, var_ref(vb_skip_flag_var(), loc), int_lit(0, int_type));
    s->body = block_of({expr_stmt(assign(var_ref(vb_skip_flag_var(), loc), int_lit(0, int_type)), loc),
                           expr_stmt(call_with_args(two, args(true)), loc), mk_stmt(StmtKind::Return, loc)},
        loc);
    f->body = block_of({s}, loc);
    if (!abstract) f->body->list().push_back(expr_stmt(call_with_args(one, args(false)), loc));
    ext().exported_.insert(f);  // (not ours to offer)
}

// Class tables, type_info, thunks and freeing destructors.
// slot: the function in place of 'one.impl' in a table of its own class. A class derived from this one in another file
// refers to it by its name if it leaves the function as it is.
void PluginParser::gnu_thunk(
    const ClassTable& t, Func* f, const SlotTarget& one, Func* slot, Func* deleter, i64 nv, i64 vcall) {
    Func* impl = one.impl;
    if (impl->is_pure || impl->cls->sd != t.c->sd || (everywhere(impl) && !for_others(impl))) return;
    if (vcall || slot != impl)
        ext().gnu_pending_.push_back(
            {f, one, slot, deleter, nv, vcall});  // (what the libraries want is known later: gnu_classes)
}
void PluginParser::gnu_thunk(const ThunkParts& x) {
    auto [f, one, slot, deleter, nv, vcall] = x;
    Func* impl = one.impl;
    auto number = [](i64 n) { return n < 0 ? "n" + std::to_string(-n) : std::to_string(n); };
    String by = vcall ? "v" + number(nv) + "_n" + std::to_string(vcall) + "_" : "h" + number(one.delta) + "_";
    if (gnu_moves(impl, f)) {
        u32 in = 0;
        const VBase* v = vbase_path(f->ty->base->base, impl->ty->base->base, &in);
        if (!v) is_base_of(f->ty->base->base, impl->ty->base->base, &in);
        by = "c" + by + (v ? "v" + number(in) + "_n" + std::to_string(v->ptr_offset) + "_" : "h" + number(in) + "_");
    }
    SrcLoc loc{};
    for (char part : {'1', '0'}) {
        if (part == '0' && !deleter) continue;
        const String own = gnu_symbol(impl, part);
        const String name = own.empty() ? own : "_ZT" + by + own.substr(2);
        if (own.empty() || !is_exported(name) || !ext().gnu_thunks_.insert(name).second) continue;
        Func* to = part == '1' ? slot : deleter;
        SlotTarget moved = one;
        moved.delta = nv, moved.vcall = vcall;
        if (vcall && part == '1') {
            to = adjuster("__ftlx_thunk<" + name + ">", f, moved);
        } else if (vcall) {
            Func* d = gnu_deleter({one.c, 0, nullptr}, 0);
            to = internal_func(interner().intern("__ftlx_thunk<" + name + ">"), void_type, {ptr(void_type)});
            Override in_to(fn_, to);
            Plugin::classes.overrider = &moved;
            Expr* self = gnu_adjusted(to->params[0], loc);
            Plugin::classes.overrider = nullptr;
            to->body = block_of({expr_stmt(call(d, {cast(self, ptr(void_type))}, loc), loc)}, loc);
            gnu_offer(name, to, everywhere(impl));
            continue;
        }
        gnu_offer(name, to, everywhere(impl));
    }
}
Expr* PluginParser::gnu_adjusted(Var* p, SrcLoc loc) {
    const auto& one = static_cast<const SlotTarget&>(*Plugin::classes.overrider);  // (adjuster sets it)
    auto moved = [&] {
        return bin(ExprKind::Add, long_type, cast(var_node(p, p->ty, loc), long_type), int_lit(one.delta, long_type));
    };
    if (!one.vcall) return moved();
    auto load = [&](Expr* a) { return pun(deref(cast(a, ptr(long_type)), loc)); };
    return bin(ExprKind::Add, long_type, moved(),
        load(bin(ExprKind::Sub, long_type, load(moved()), int_lit(one.vcall, long_type))));
}
bool PluginParser::gnu_offer(const String& name, Func* f, bool weak) {
    if (!is_exported(name)) return false;
    use(f);
    if (Ftlx::dyn.meets() || Ftlx::apple) unit_name(name, weak, false);
    ext().exports.push_back({name, fn_id(f)});
    return true;
}
// For c's functions that override those of its virtual bases: the distance is in that base's table, since a class
// derived from c has the base elsewhere.
void PluginParser::gnu_vthunks(Type* c) {
    const Vec<BaseNode> ns = base_nodes(c, true);
    for (usize i = 1; i < ns.size(); ++i) {
        usize r = i;
        while (r && !ns[r].virt) r = usize(ns[r].up);
        if (!r || !ns[i].t->sd->polymorphic) continue;
        if (auto [p, v] = primary_class(ns[usize(ns[i].up)].t); !ns[i].virt && p && !v && p->sd == ns[i].t->sd)
            continue;
        Vec<WordBefore> in;
        words_before_slots(ns[r].t, true, in);
        Vec<Func*> fs(ns[i].t->sd->vtable.begin(), ns[i].t->sd->vtable.end());
        for (Func* f : fs) {
            SlotTarget one{c, nullptr, ns[i].off, 0, 0};
            const bool dtor = f->method == S_dtor;
            one.impl = c->sd->poly_repeat ? subobject_overrider(c, ns[i].off, f, &one.to) : final_overrider(c, f);
            if (one.impl->cls->sd != c->sd) continue;
            i64 vcall = 0;
            for (usize k = 0; !vcall && k < in.size(); ++k)
                if (Func* x = in[k].f;
                    x && (x == f || (dtor && x->method == S_dtor) || overrides(f, x) || overrides(x, f)))
                    vcall = 8 * i64(k + 3);
            if (!vcall)
                fatal(SrcLoc{}, "internal: '{}' has no distance in the tables of '{}'", signature(f),
                    Types::display(ns[r].t));
            gnu_thunk({c, 0, nullptr}, f, one, nullptr, dtor ? gnu_deleter({c, 0, nullptr}, 0) : nullptr,
                i64(ns[r].off) - i64(ns[i].off), vcall);
        }
    }
}
// A static variable of an inline function: Z function E name, and which of those with that name, without _Z.
String PluginParser::gnu_local(Func* f, u32 name, const Var* v) {
    if (!f || !everywhere(f)) return "";
    String r = gnu_symbol(f, '4');
    if (r.empty()) return r;
    Vec<const Var*> before;
    for (const FnStatic& s : fn_statics_) {
        if (s.var == v) break;
        if (s.fn == f && s.name == name && !contains(before, s.var)) before.push_back(s.var);
    }
    StringView n = interner().name(name);
    r = "Z" + r.substr(2) + "E" + std::to_string(n.size()) + String(n);
    if (usize k = before.size()) r += k <= 10 ? "_" + std::to_string(k - 1) : "__" + std::to_string(k - 1) + "_";
    return r;
}
// Code of any compiler may be the first to make the variable, so g++'s guard decides who does. done: sets ftlc's own
// guard, which has the variable's place in the order of destruction; this module destroys it only if it made it.
Expr* PluginParser::gnu_static(u32 name, Var* v, Var* guard, Expr* init, Expr* done, SrcLoc loc) {
    const String symbol = Ftlx::itanium && Ftlx::dyn.system && !in_runtime() ? gnu_local(fn_, name, v) : String();
    if (symbol.empty()) return comma(init, done);
    Var* g = new_global("__ftlx_guard<" + symbol + ">", long_type);
    g->referenced = g->written = true;
    ext().gnu_guards_.push_back({g, "_ZGV" + symbol});
    auto fn = [&](usize k) {
        Func*& f = ext().gnu_guard_[k];
        if (!f) {
            f = internal_func(interner().intern(k ? "__ftlx_guard_release" : "__ftlx_guard_acquire"),
                k ? void_type : int_type, {ptr(long_type)});
            f->is_noexcept = true;
            import_function(f, k ? "__cxa_guard_release" : "__cxa_guard_acquire");
        }
        return call(f, {addr_of(var_ref(g, loc))}, loc);
    };
    Var* mine = new_temp(int_type, loc);
    Expr* open = bin(ExprKind::Eq, int_type,
        bin(ExprKind::BitAnd, long_type, var_ref(g, loc), int_lit(Ftlx::arm64 ? 1 : 255, long_type)),
        int_lit(0, long_type));
    Expr* e = comma(assign(var_ref(mine, loc), cond_of({int_type, open, fn(0), int_lit(0, int_type)}, loc)),
        when(bin(ExprKind::Ne, int_type, var_ref(mine, loc), int_lit(0, int_type)), comma(init, fn(1)), loc));
    return comma(comma(e, done),
        when(bin(ExprKind::Eq, int_type, var_ref(mine, loc), int_lit(0, int_type)),
            assign(var_ref(guard, loc), int_lit(INT64_MAX, long_type)), loc));
}
// What every file may have: g++ makes a class's tables where its first function that isn't inline is, or in every file
// that needs them. Used by name, so that all have one.
bool PluginParser::gnu_shares() {
    bool changed = false;
    for (; ext().gnu_shared_done_ < ext().gnu_shared_.size(); ++ext().gnu_shared_done_) {
        const SharedName x = ext().gnu_shared_[ext().gnu_shared_done_];
        GnuSymbol o{x.what, {}};
        if (gnu_symbol_type(x.c, o)) changed |= share_variable(x.g, o.r);
    }
    for (; ext().gnu_infos_done_ < ext().gnu_infos_named_.size(); ++ext().gnu_infos_done_)
        changed |= share_variable(ext().gnu_infos_named_[ext().gnu_infos_done_].first,
            String(ext().gnu_infos_named_[ext().gnu_infos_done_].second));
    for (; ext().gnu_guards_done_ < ext().gnu_guards_.size(); ++ext().gnu_guards_done_)
        changed |= share_variable(
            ext().gnu_guards_[ext().gnu_guards_done_].first, String(ext().gnu_guards_[ext().gnu_guards_done_].second));
    return changed;
}
// Classes with virtual functions that are defined here: their tables, if this file is where others look for them, and
// what derived classes refer to.
bool PluginParser::gnu_classes() {
    bool changed = false;
    for (usize i = 0; i < prog_.funcs.size(); ++i) {
        Func* f = prog_.funcs[i];
        if (!f->is_virtual || !f->cls || f->runtime || f->is_pure || !(f->body || f->lazy) || ext().imports.contains(f))
            continue;
        const bool instance = for_others(f);
        if ((everywhere(f) && !instance) || ext().gnu_seen_.contains(f)) continue;
        ext().gnu_seen_.insert(f);
        GnuSymbol o{"", {}};
        if (!gnu_symbol_type(f->cls, o)) continue;
        Func* key = nullptr;
        for (Func* m : f->cls->sd->methods)
            if (m->is_virtual && !m->is_pure && !m->is_ctor && !m->implicit && !everywhere(m)) {
                key = m;
                break;
            }
        const bool tables = (instance || key == f) && is_exported("_ZTV" + o.r);
        if (tables || Ftlx::dyn.shared || any_of(ext().wanted_, [](const String& n) {
                return n.starts_with("_ZTh") || n.starts_with("_ZTv") || n.starts_with("_ZTc");
            })) {
            gnu_group(f->cls), changed = true;
            if (!f->cls->sd->vbases.empty() && ext().gnu_vthunks_done_.insert(f->cls->sd).second) gnu_vthunks(f->cls);
        }
        if ((instance || key == f) && is_exported("_ZTI" + o.r)) gnu_type(f->cls), changed = true;
        if ((instance || key == f) && !f->cls->sd->vbases.empty() && is_exported("_ZTT" + o.r))
            vtt_var(f->cls), changed = true;
        if (f->method == S_dtor)
            if (String n = gnu_symbol(f, '0'); !n.empty() && is_exported(n))
                changed |= gnu_offer(n, gnu_deleter({f->cls, 0, nullptr}, 0), instance);
    }
    for (; ext().gnu_pending_done_ < ext().gnu_pending_.size(); ++ext().gnu_pending_done_)
        gnu_thunk(ThunkParts(ext().gnu_pending_[ext().gnu_pending_done_])), changed = true;
    return changed;
}

String PluginParser::gnu_symbol(Var* v) {
    GnuSymbol o{"_Z", {}};
    StructDef* outer = nullptr;
    u32 ns = 0, name = v->name;
    if (auto it = ext().members_.find(v); it != ext().members_.end())
        outer = it->second.first, name = it->second.second;
    else if (ext().var_insts_.contains(v) || !ext().inline_vars_.contains(v) || ext().std_vars_.contains(v)) return "";
    else ns = ext().var_ns_[v];
    StringView n = interner().name(name);
    if (String in = outer ? String() : ns_prefix(ns); n.starts_with(in)) n = n.substr(in.size());
    const String tags = gnu_tags(v->ty, outer, ns, nullptr);
    if (!outer && !ns && tags.empty()) return String(n);
    const bool nested = gnu_nested(outer, ns);
    if (nested) o.r += 'N';
    if (!gnu_scope(outer, ns, o)) return "";
    word_to(o, n);
    o.r += tags;
    if (nested) o.r += 'E';
    return o.r;
}

}
}
