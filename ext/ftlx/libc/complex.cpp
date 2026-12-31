// ftlc-ext: complex numbers of the system's C library: long double _Complex, and the functions of <complex.h> with their real types.
namespace Ftl {

// __builtin_csqrtf and so on: the C library's functions of complex numbers. g++'s <complex> uses them without <complex.h>.
Func* Parser::ftlx_complex_function(StringView name, SrcLoc loc) {
    StringView s = name;
    Type* part = double_type;
    if (s.ends_with('f')) s.remove_suffix(1), part = float_type;
    else if (s.ends_with('l')) s.remove_suffix(1), part = x87_ld() ? ld_type() : ldouble_type;
    static const char* const names[] = {
        "abs", "arg", "acos", "asin", "atan", "cos", "sin", "tan", "acosh", "asinh", "atanh", "cosh", "sinh", "tanh", "exp", "log", "sqrt", "pow"};
    const auto at = std::ranges::find_if(names, [&](const char* n) { return s.starts_with('c') && s.substr(1) == n; });
    if (at == std::end(names)) return nullptr;
    const u32 sym = interner().intern(String(name));
    Func*& f = ftlx_complex_functions_[sym];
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
// The complex types that upstream doesn't have: of long double (with the system's C library), of _Float32 and _Float64 (with g++'s).
const char* Parser::ftlx_cplx_name(Type* part) {
    if (in_runtime()) return nullptr;
    if (is_ld(part)) return Ftlx::dyn.system ? "__ftl_cplxld" : nullptr;
    if (!Ftlx::gnu_std || !cxx() || !part->is_float()) return nullptr;
    return same_type(part, floatn_type(S__Float32)) ? "__ftl_cplxf32" : same_type(part, floatn_type(S__Float64)) ? "__ftl_cplxf64" : nullptr;
}
// A struct of the runtime by its name. The library image holds back what the program doesn't mention.
Type* Parser::ftlx_runtime_tag(StringView name) {
    const u32 sym = interner().intern(name);
    if (!tags_.contains(sym)) need_decl(sym);
    if (!tags_.contains(sym) && lx_.lib_load) demand_records(sym);
    auto it = tags_.find(sym);
    return it == tags_.end() ? nullptr : it->second;
}
// The type in which the runtime computes with T.
Type* Parser::ftlx_cplx_plain(Type* t) {
    const u32 n = t->sd->name;
    return n == S___ftl_cplxf32 ? cplx_type(float_type) : n == S___ftl_cplxf64 ? cplx_type(double_type) : t;
}
// csqrtl and so on with the system's C library: those of <complex.h> with their real types (upstream's take double _Complex).
Func* Parser::ftlx_complex_long(const Func* f, SrcLoc loc) {
    const StringView n = interner().name(f->name);
    return n.size() > 4 && n[0] == 'c' && n.back() == 'l' ? ftlx_complex_function(n, loc) : nullptr;
}

}
