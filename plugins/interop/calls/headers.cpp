// --libc=system: the system's C headers are read, and what they declare is the system's.
namespace Ftl {
namespace {

// Macros that #ifdef doesn't find: glibc's checks for _FORTIFY_SOURCE need gcc's __builtin_va_arg_pack.
bool unseen_macro(const Preprocessor&, u32 name) {
    static const u32 checks = interner().intern("_FORTIFY_SOURCE");
    return name == checks;
}

// Whether FTLC's function e makes place for the one that a header declares: 1 the system's is another one, 0 both are the
// same, as it is built in. -1: e isn't a function of C.
int PluginParser::system_declares(const Entry* e) const {
    if (!Ftlx::dyn.system || !e || e->kind != EntryKind::Func || in_runtime()) return -1;
    const Func* f = static_cast<const Func*>(e->p);
    if (!f->runtime || !(f->c_runtime || f->extern_c || !cxx())) return -1;
    return cxx() || !builtin_in_c(interner().name(f->name));
}
// In C++ also those that are built in are declared anew: FTLC's has C++ overloads (strchr). The declaration leads to it.
Func* PluginParser::beside_builtin(Func* f, const Entry& was) {
    if (!builtin_in_c(interner().name(f->name)) || !f->extern_c || was.kind != EntryKind::Func || is(Tok::LBrace)) return f;
    for (Func* l = static_cast<Func*>(was.p); l; l = l->next_overload)
        if (l->c_runtime && same_signature(l->ty, f->ty) && same_type(l->ty->base, f->ty->base))
            return f->link = l, c_lib_prototyped_.insert(l), f;
    return f;
}

}
}
