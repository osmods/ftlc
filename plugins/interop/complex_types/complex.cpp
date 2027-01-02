// Complex numbers of the system's C library: long double _Complex, and the functions of <complex.h> with their real
// types.
namespace Ftl {

// __builtin_csqrtf and so on: the C library's functions of complex numbers. g++'s <complex> uses them without
// <complex.h>.
Func* PluginParser::complex_function(StringView name, SrcLoc loc) {
    StringView s = name;
    Type* part = double_type;
    if (s.ends_with('f')) s.remove_suffix(1), part = float_type;
    else if (s.ends_with('l')) s.remove_suffix(1), part = x87_ld() ? ld_type() : ldouble_type;
    static const char* const names[] = {"abs", "arg", "acos", "asin", "atan", "cos", "sin", "tan", "acosh", "asinh",
        "atanh", "cosh", "sinh", "tanh", "exp", "log", "sqrt", "pow"};
    const auto at = std::ranges::find_if(names, [&](const char* n) { return s.starts_with('c') && s.substr(1) == n; });
    if (at == std::end(names)) return nullptr;
    if (Ftlx::arm64 && name.ends_with('l')) return Ftlx::dyn.system ? rt_func("__ftl_cld_" + String(s)) : nullptr;
    const u32 sym = interner().intern(String(name));
    Func*& f = ext().complex_functions_[sym];
    if (f) return f;
    Type* const c = cplx_type(part);
    Type* const result = at < names + 2 ? part : c;
    Type* const by_value = ref(c);  // (as a declaration's parameters: a reference to a copy)
    by_value->copy_in = true;
    Vec<Type*> ps(at == std::end(names) - 1 ? 2 : 1, by_value);
    f = arena().make<Func>();
    f->name = sym, f->loc = loc, f->extern_c = true, f->is_noexcept = true;
    f->hidden = result->is_aggregate();
    f->ty = func(result, ps, false);
    Vec<Var*> params;
    add_sret_param(f->ty, params, nullptr);
    prog_.funcs.push_back(f);
    return f;
}
// The complex types that FTLC doesn't have: of long double (with the system's C library), of _Float32 and _Float64
// (with g++'s).
const char* PluginParser::cplx_name(Type* part) {
    if (in_runtime()) return nullptr;
    if (is_ld(part) || (Ftlx::arm64 && same_type(part, ldouble_type)))
        return Ftlx::dyn.system ? "__ftl_cplxld" : nullptr;
    if (!Ftlx::other_std || !cxx() || !part->is_float()) return nullptr;
    return same_type(part, floatn_type(S__Float32)) ? "__ftl_cplxf32"
        : same_type(part, floatn_type(S__Float64))  ? "__ftl_cplxf64"
                                                    : nullptr;
}
// A struct of the runtime by its name. The library image holds back what the program doesn't mention.
Type* PluginParser::runtime_tag(StringView name) {
    const u32 sym = interner().intern(name);
    if (!tags_.contains(sym)) need_decl(sym);
    if (!tags_.contains(sym) && lx_.lib_load) demand_records(sym);
    auto it = tags_.find(sym);
    return it == tags_.end() ? nullptr : it->second;
}
// Which of them a type is.
enum class ComplexKind : u8 { No, F32, F64, Long };
static ComplexKind complex(const Type* t) {
    static const u32 names[] = {
        interner().intern("__ftl_cplxf32"), interner().intern("__ftl_cplxf64"), interner().intern("__ftl_cplxld")};
    if (!t->is_struct()) return ComplexKind::No;
    const u32 n = t->sd->name;
    return n == names[0] ? ComplexKind::F32
        : n == names[1]  ? ComplexKind::F64
        : n == names[2]  ? ComplexKind::Long
                         : ComplexKind::No;
}
// The type in which the runtime computes with T.
Type* PluginParser::cplx_plain(Type* t) {
    const ComplexKind k = complex(t);
    return k == ComplexKind::F32 ? cplx_type(float_type) : k == ComplexKind::F64 ? cplx_type(double_type) : t;
}
Expr* PluginParser::complex_make(Type* t, Expr* re, Expr* im, SrcLoc loc) {
    if (Type* plain = cplx_plain(t); plain != t) return reinterpret128(cplx_make(plain, re, im, loc), t);
    if (complex(t) != ComplexKind::Long) return nullptr;
    Type* part = cplx_part(t);
    if (Ftlx::arm64) {
        f64 r, i, none;
        if (fold_wide() && !is_cplx(re->ty) && !is_cplx(im->ty) && cplx_const(re, &r, &none)
            && cplx_const(im, &i, &none))
            return cplx_lit(r, i, t, loc);
        return call_func(rt_func("__ftl_cld_mk"), {cast(re, part), cast(im, part)}, loc);
    }
    re = to_sf(re, part), im = to_sf(im, part);
    if (SfBits b; fold_wide() && sf_const_bits(re, &b) && sf_const_bits(im, &b)) {
        Expr* l = mk(ExprKind::InitList, t, loc);
        l->args() = {re, im};
        return l;
    }
    return call_func(rt_func("__ftl_cld_mk"), {re, im}, loc);
}
Expr* PluginParser::to_complex(Expr* e, Type* t) {
    if (Type* plain = cplx_plain(t); plain != t) return reinterpret128(to_cplx(e, plain), t);
    if (is_cplx(e->ty))
        if (Type* plain = cplx_plain(Types::unqual(e->ty)); plain->sd != e->ty->sd)
            return to_cplx(reinterpret128(e, plain), t);
    // (between double _Complex, in which FTLC computes, and long double's on ARM64)
    const bool from = Ftlx::arm64 && complex(Types::unqual(e->ty)) == ComplexKind::Long;
    if (from || (Ftlx::arm64 && complex(t) == ComplexKind::Long)) {
        Type* const d = cplx_type(double_type);
        if (from) return to_cplx(call_func(rt_func("__ftl_cld_narrow"), {e}, e->loc), t);
        return call_func(rt_func("__ftl_cld_wide"), {to_cplx(e, d)}, e->loc);
    }
    return nullptr;
}
// FTLC computes with two values of 16 bytes by the functions for __float128; for long double there are others.
StringView PluginParser::complex_runtime(StringView name, const Vec<Expr*>& args) {
    static constexpr StringView fns[][2] = {{"__ftl_cf128_add", "__ftl_cld_add"}, {"__ftl_cf128_sub", "__ftl_cld_sub"},
        {"__ftl_cmulf128", "__ftl_cld_mul"}, {"__ftl_cdivf128", "__ftl_cld_div"}, {"__ftl_cf128_eq", "__ftl_cld_eq"},
        {"__ftl_cf128_neg", "__ftl_cld_neg"}, {"__ftl_cf128_conj", "__ftl_cld_conj"}};
    if (args.empty() || complex(args[0]->ty) != ComplexKind::Long) return name;
    for (const auto& [quad, own] : fns)
        if (name == quad) return rt_func(own), own;
    return name;
}
// CMPLXL, creall, cimagl, conjl and cprojl in long double.
Expr* PluginParser::long_complex_builtin(StringView name, SrcLoc loc) {
    if (in_runtime() || !(x87_ld() || (Ftlx::arm64 && Ftlx::dyn.system)) || peek(1).kind != Tok::LParen) return nullptr;
    // (asked for only where it is needed: ld_type notes that the program has a long double)
    auto ld = [&] { return x87_ld() ? ld_type() : ldouble_type; };
    if (name == "CMPLXL" && Ftlx::dyn.system && !cxx()) {
        auto a = call_args();
        if (a.size() != 2) fatal(loc, "CMPLX expects 2 arguments");
        return cplx_make(cplx_type(ld()), a[0], a[1], loc);
    }
    const int k = name == "creall" ? 0 : name == "cimagl" ? 1 : name == "conjl" ? 2 : name == "cprojl" ? 3 : -1;
    if (k < 0 || (k >= 2 && !Ftlx::dyn.system)) return nullptr;
    next();
    expect(Tok::LParen);
    Expr* a = to_cplx(rvalue(assignment()), cplx_type(ld()));
    expect(Tok::RParen);
    if (k >= 2) return call_func(rt_func(k == 2 ? "__ftl_cld_conj" : "__ftl_cld_cproj"), {a}, loc);
    return cast(member(materialize(a), a->ty->sd->fields[k]), ld());
}
// csqrtl and so on with the system's C library: those of <complex.h> with their real types (FTLC's take double
// _Complex).
Func* PluginParser::complex_long(const Func* f, SrcLoc loc) {
    const StringView n = interner().name(f->name);
    return n.size() > 4 && n[0] == 'c' && n.back() == 'l' ? complex_function(n, loc) : nullptr;
}

}
