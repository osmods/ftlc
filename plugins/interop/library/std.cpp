// -stdlib=libstdc++, g++'s C++ library in place of ftlc's own.
// FTLC has no namespace std: its library's names are in the global scope, marked rt, and "std::" in front of them is
// skipped wherever the parser asks for S_std. Here the program's word std is another symbol with the same spelling, so
// an ordinary namespace.
namespace Ftl {
namespace {

void PluginParser::rename_std(LexResult& lx, usize from) {
    const u32 other = interner().twin("std"), ranges = interner().twin("ranges"), views = interner().twin("views");
    const u32 co[] = {interner().intern("co_await"), interner().intern("co_yield"), interner().intern("co_return")};
    const u32 file_end = interner().intern("__ftl_tu_end");
    Vec<usize> coroutines;  // the files with some: where each begins
    for (usize k = from, file = from; k < lx.tokens.size(); ++k)
        if (Token& t = lx.tokens[k]; t.kind == Tok::Ident && t.sym == file_end) file = k + 1;
        else if (t.kind == Tok::Ident && contains(co, t.sym) && (coroutines.empty() || coroutines.back() != file))
            coroutines.push_back(file);
        else if (t.kind == Tok::Ident && (t.sym == S_std || t.sym == S_ranges || t.sym == S_views))
            t.sym = t.sym == S_std  ? other
                : t.sym == S_ranges ? ranges
                                    : views;  // (std::ranges::x is a name of its own in FTLC's library too)
    Ftlx::std_symbol = other;
    while (!coroutines.empty()) add_coroutines(lx, coroutines.back()), coroutines.pop_back();
}

// The program's namespace std, or -1.
isize PluginParser::other_std_ns() const {
    const Entry* e = Ftlx::other_std ? lookup_in(0, Ftlx::std_symbol) : nullptr;
    return e && e->kind == EntryKind::Namespace ? isize(e->value) : -1;
}
// A type of the program's std that the language itself needs; HEADER is where it is.
Type* PluginParser::other_std_type(StringView name, const char* header, SrcLoc loc) {
    const isize ns = other_std_ns();
    const Entry* e = ns < 0 ? nullptr : lookup_in(u32(ns), interner().intern(name));
    if (!e || e->kind != EntryKind::Type) fatal(loc, "this needs 'std::{}': include <{}>", name, header);
    return static_cast<Type*>(e->p);
}

// <=>: inside, the parser computes with FTLC's three types, numbers with a category. What the program sees is the class
// of <compare>.
constexpr const char* ordering_names[] = {"strong_ordering", "weak_ordering", "partial_ordering"};
int PluginParser::std_ordering_kind(const Type* t) const {
    if (!Ftlx::other_std || !t || !t->is_struct() || !t->sd || in_runtime()) return ordering_kind(t);
    const isize ns = other_std_ns();
    if (ns < 0 || t->sd->ns != u32(ns) || t->sd->outer || t->sd->fields.empty()) return -1;
    for (int k = 0; k < 3; ++k)
        if (interner().name(t->sd->name) == ordering_names[k]) return k;
    return -1;
}
// The class's object as FTLC's number, and back.
Expr* PluginParser::std_ordering_in(Expr* e) {
    if (!e || !Ftlx::other_std || !e->ty->is_struct()) return e;
    const int k = std_ordering_kind(Types::unqual(e->ty));
    if (k < 0) return e;
    const Field& f = e->ty->sd->fields[0];
    Expr* v = cast(rvalue(member(materialize(e), f.offset, f.ty)), int_type);
    if (k == 2 && Ftlx::std_unordered != 2) {
        Var* t = new_temp(int_type, e->loc);
        v = comma(assign(var_ref(t, e->loc), v),
            cond_of(
                {int_type,
                    bin(ExprKind::Eq, cmp_type(), var_ref(t, e->loc), int_lit(Ftlx::std_unordered, int_type, e->loc)),
                    int_lit(2, int_type, e->loc), var_ref(t, e->loc)},
                e->loc));
    }
    return cast(v, ordering_type(k));
}
// __builtin_ftl_std_handle(P), for coroutines.cpp: an object of std::coroutine_handle<P>.
Expr* PluginParser::std_handle(SrcLoc loc) {
    next();
    expect(Tok::LParen);
    Type* of =
        type_name();  // (not named after a class of <future>: that word would turn exceptions on in the whole compiler)
    expect(Tok::RParen);
    const u32 sym = interner().intern("coroutine_handle");
    const isize ns = other_std_ns();
    const Entry* e = ns < 0 ? lookup_in(0, sym) : lookup_in(u32(ns), sym);
    if (!e || e->kind != EntryKind::Template) fatal(loc, "this needs 'std::coroutine_handle': include <coroutine>");
    return deref(
        cast(int_lit(0, long_type, loc), ptr(instantiate_class(static_cast<TemplateDef*>(e->p), {{of, 0}}))), loc);
}
// A function of the program with the name of one of FTLC's library: a chain of its own, so that none of the library's
// C++ overloads takes part. A C function's declaration (int abs(int)) stays the library's own, which is the system's.
// (macOS: a C function that Apple's headers declare is the system's, and FTLC's of that name another one.)
bool PluginParser::own_library(const Entry* e) const {
    if (!e || in_runtime()) return false;
    if (Ftlx::apple && e->kind == EntryKind::Func && static_cast<const Func*>(e->p)->c_runtime)
        return cxx() || !builtin_in_c(interner().name(static_cast<const Func*>(e->p)->name));
    if (!cxx()) return false;
    if (e->kind == EntryKind::Func) return static_cast<const Func*>(e->p)->runtime;
    return e->kind == EntryKind::Template && static_cast<const TemplateDef*>(e->p)->runtime
        && !static_cast<const TemplateDef*>(e->p)->is_class;
}
Func* PluginParser::beside_library(Func* f, const Entry& was) {
    if (f->extern_c) ext().c_functions_.try_emplace(f->name, f);
    if (const u32 label = lx_.asm_labels.empty() ? 0 : asm_label(f->name, f->loc)) return ext().labels_[f] = label, f;
    if ((!Ftlx::apple || builtin_in_c(interner().name(f->name))) && f->extern_c && was.kind == EntryKind::Func && !is(Tok::LBrace))
        for (Func* l = static_cast<Func*>(was.p); l; l = l->next_overload)
            if (l->c_runtime && same_signature(l->ty, f->ty) && same_type(l->ty->base, f->ty->base))
                return f->link = l, c_lib_prototyped_.insert(l), f;
    return f;
}
Expr* PluginParser::std_ordering_out(Expr* e, Type* as) {
    const int own = Ftlx::other_std && e && !in_runtime() ? ordering_kind(Types::unqual(e->ty)) : -1;
    if (own < 0) return e;
    const int k = as ? std_ordering_kind(Types::unqual(as)) : own;
    if (k < 0) return e;
    Type* t = other_std_type(ordering_names[k], "compare", e->loc);
    if (t->sd->fields.empty())
        fatal(e->loc, "this needs the 'std::{}' of <compare>", ordering_names[k]);  // (a program's own)
    Expr* v = cast(e, int_type);
    if (own == 2 && Ftlx::std_unordered != 2) {
        Var* n = new_temp(int_type, e->loc);
        v = comma(assign(var_ref(n, e->loc), v),
            cond_of({int_type, bin(ExprKind::Eq, cmp_type(), var_ref(n, e->loc), int_lit(2, int_type, e->loc)),
                        int_lit(Ftlx::std_unordered, int_type, e->loc), var_ref(n, e->loc)},
                e->loc));
    }
    Expr* l = mk(ExprKind::InitList, t, e->loc);
    l->args().push_back(cast(v, t->sd->fields[0].ty));
    Var* o = prvalue_temp(t, e->loc);
    return comma(bin(ExprKind::Assign, t, var_ref(o, e->loc), l), var_ref(o, e->loc));
}

}
}
