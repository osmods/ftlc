// ftlc-ext: which constants name a function. With real function pointers the front end still folds a function's address to
// its number (Parser::func_id), and the type says that it is one: an Int node other than 0 (null) and -1 (never evaluated)
// whose type is a pointer to function is always such a number. A number the program itself turns into such a pointer, and an
// address it turns into something else, stays a Cast (Parser::scalar_cast). In static data an address is a relocation to a
// variable that stands for the function (ProgramExt::fn_vars). Included at the end of front/ast.h.
#pragma once

namespace Ftl::Ftlx {
inline bool marks_fn() { return real_fnptr; }  // function addresses stay recognisable
inline bool keeps_names() { return tables; }  // what ftlx/cxx/names.cpp goes by
inline bool fn_type(const Type* t) {
    return t && (t->kind == TypeKind::Func || ((t->kind == TypeKind::Ptr || t->kind == TypeKind::Ref) && t->base && t->base->kind == TypeKind::Func));
}
inline bool names_fn(const Expr* e) { return marks_fn() && e->kind == ExprKind::Int && e->ival > 0 && fn_type(e->ty); }
inline bool mixes_fn(const Expr* e, const Type* to) { return marks_fn() && e->kind == ExprKind::Int && e->ival && fn_type(e->ty) != fn_type(to); }
// -fabi=gnu: a pointer to a member function. In memory and between functions that others may call it is g++'s: two words {address, or 8 * slot +
// 1 if virtual; what to add to 'this'}. Inside a function
// it stays upstream's one value: the first word, and the second from bit 48 on (ftlx/lower_members.inc).
inline bool two_words(const Type* t) { return gnu && t && t->mem_of && t->kind == TypeKind::Ptr && t->base && t->base->kind == TypeKind::Func; }
// -fabi=gnu: a pointer to a data member. Upstream's value is the place + 1, 0 is null; g++ has the place and -1. Again only memory and calls
// from outside have g++'s; images of globals get it at the end (ftlx_finish).
inline bool data_member(const Type* t) { return gnu && t && t->mem_of && t->kind != TypeKind::Ptr; }
inline bool has_data_member(const Type* t) {
    if (t->kind == TypeKind::Array) return t->base && t->count > 0 && has_data_member(t->base);
    if (!t->is_struct()) return data_member(t);
    if (!t->sd || !t->sd->complete || t->sd->is_union) return false;
    for (const BaseSpec& b : t->sd->bases)
        if (has_data_member(b.ty)) return true;
    for (const Field& m : t->sd->fields)
        if (m.ty && m.ty->kind != TypeKind::Ref && has_data_member(m.ty)) return true;
    return false;
}
// f(place) for each of them in a t. One in a union isn't found: which member is alive isn't known.
template <class F> void each_data_member(const Type* t, u64 at, const F& f) {
    if (data_member(t)) return f(at);
    if (t->kind == TypeKind::Array && t->base && t->count > 0) {
        const bool any = has_data_member(t->base);
        for (i64 k = 0; any && k < t->count; ++k) each_data_member(t->base, at + u64(k) * t->base->size, f);
        return;
    }
    if (!t->is_struct() || !t->sd || !t->sd->complete || t->sd->is_union) return;
    for (const BaseSpec& b : t->sd->bases)
        if (!b.is_virtual) each_data_member(b.ty, at + b.offset, f);
    for (const Field& m : t->sd->fields)
        if (!m.variant && !m.in_union && m.ty && m.ty->kind != TypeKind::Ref) each_data_member(m.ty, at + m.offset, f);
}
constexpr i64 first_fn = 16;  // Parser::first_func_id
}
