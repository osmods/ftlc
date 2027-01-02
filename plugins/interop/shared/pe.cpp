#pragma once
// Windows: what the loader gets from us (src/os/windows/pe.h writes it), and the DLL's entry function.
#include "interop/shared/lower.cpp"
#include "interop/shared/unwind.cpp"

namespace Ftl {
namespace {
// int entry(void* dll, int why, void*): the slots, then the library's constructors, then its own DllMain.
void PluginParser::dll_main(Func* start) {
    SrcLoc loc{};
    Func* user = nullptr;
    for (Func* f : prog_.funcs)
        if (!f->runtime && f->body && !f->cls && interner().name(f->name) == "DllMain") user = f;
    Func* d = internal_func(interner().intern("__ftlx_dll_main"), int_type, {ptr(void_type), int_type, ptr(void_type)});
    Override in_d(fn_, d);
    Override keep_ret(ret_slot_, static_cast<Var*>(nullptr));
    d->locals.resize(d->params.size());
    auto param = [&](usize k) { return var_ref(d->params[k], loc); };
    auto returns = [&](Expr* e) {
        Stmt* r = mk_stmt(StmtKind::Return, loc);
        r->expr = e;
        return r;
    };
    auto if_ = [&](Expr* e, Stmt* then) {
        Stmt* s = mk_stmt(StmtKind::If, loc);
        s->expr = e, s->body = then;
        return s;
    };
    Vec<Stmt*> list;
    list.push_back(if_(bin(ExprKind::Eq, int_type, call(rt_func("__ftl_x_dll_enter"), {param(1)}, loc), int_lit(0, int_type, loc)),
        returns(int_lit(0, int_type, loc))));
    list.push_back(if_(bin(ExprKind::Eq, int_type, param(1), int_lit(1, int_type, loc)), expr_stmt(call(start, {}, loc), loc)));
    if (user && user->ty->params.size() != 3) fatal(user->loc, "DllMain has three parameters");
    if (user) use(user);
    list.push_back(returns(user ? cast(call(user, {param(0), cast(param(1), user->ty->params[1]), param(2)}, loc), int_type)
                                : int_lit(1, int_type, loc)));
    d->body = mk_stmt(StmtKind::Block, loc);
    d->body->list() = std::move(list);
    use(d);
    ext().start = isize(fn_id(d));
}
}
}

namespace Ftl::Backend {
using IR::ext;

[[maybe_unused]] static void pe_fill(const IR::Module& m, Plugin::PeImage& x) {
    using Slot = Ftlx::Slot;
    const auto& at = *x.at;
    x.library = Ftlx::dyn.shared, x.name = Ftlx::dyn.soname;
    if (x.library && ext(m).start >= 0) x.entry = x.text + u64(ext(m).fns[usize(ext(m).start)]->text_pos);
    auto put = [&](u64 place, u64 v) { std::memcpy(x.bytes(place), &v, 8); };
    for (usize g = 0; g < m.globals.size(); ++g) {
        if (m.globals[g].name != "__ftl_x_tls_directory" || !(*x.live)[g]) continue;
        x.tls = at[g];
        put(x.tls, x.tls_start), put(x.tls + 8, x.tls_start + x.tls_size), put(x.tls + 16, x.tls + 40);
        put(x.tls + 32, u64(std::countr_zero(x.tls_align) + 1) << 52);
        for (u64 k : {0, 8, 16}) x.words.push_back(x.tls + k);
    }
    for (const Slot& s : ext(m).slots) {
        if (!(*x.live)[s.global]) continue;
        const u64 place = at[s.global] + s.offset;
        if (s.kind == Slot::TlsOffset && s.own >= 0) put(place, at[s.own] - x.tls_start);
        else if (s.kind == Slot::Address) {
            if (s.addend) fatal("'%s': static data can't hold an address inside another file's variable on Windows", s.symbol.c_str());
            const Ftlx::Library* from = nullptr;
            for (const Ftlx::Library& l : Ftlx::dyn.libs)
                if (!from && l.defines.contains(s.symbol)) from = &l;
            if (from) x.binds.push_back({place, s.symbol, from->soname});
            else if (!s.optional) fatal("'%s' is not defined here and in none of the linked DLLs", s.symbol.c_str());
        } else if (s.kind != Slot::TlsModule) fatal("internal: a slot of kind %d on Windows", int(s.kind));
    }
    each_frame(*x.frames, [&](u32 from, u32 to, Vec<u8> info) { x.unwind.push_back({x.text + from, x.text + to, std::move(info)}); });
    std::ranges::sort(x.unwind, {}, &Plugin::PeImage::Unwind::from);
    for (const auto& [name, k] : ext(m).exports)
        if (const IR::Function* f = ext(m).fns[k]; f && f->text_pos >= 0) x.exports.push_back({name, x.text + u64(f->text_pos)});
    for (const auto& [name, g] : ext(m).var_exports)
        if (!m.globals[g].tls) x.exports.push_back({name, at[g]});
}
}
