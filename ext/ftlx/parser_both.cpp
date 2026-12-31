// ftlc-ext: the parser's parts that both the libraries and incremental builds need: names of things, and the address of a
// function in static data.
#include "ftlx/ftlx.h"

namespace Ftl {
namespace {

void Parser::ftlx_note_global(Var* g, bool is_inline) {
    if (Ftlx::dyn.unit && weak_definition()) ftlx_weak_vars_.insert(g);
    if (in_runtime()) {
        if (runtime_c_pos(pos_) ) ftlx_rt_vars_.insert(g);
        CXX_FN(else if (Ftlx::tables && !decl_internal_) ftlx_inline_vars_.insert(g), ftlx_std_vars_.insert(g);)
#ifdef FTLC_EXT_CXX
    } else if (Ftlx::keeps_names() && cxx() && !decl_internal_ && (cur_ns_ || is_inline)) {
        ftlx_inline_vars_.insert(g);
        ftlx_var_ns_.try_emplace(g, cur_ns_);
#endif
    } else if (!decl_internal_ && !cur_ns_) {
        ftlx_user_vars_.insert(g);
    }
}

// A variable first named by an `extern` inside a function.
void Parser::ftlx_note_extern(Var* g, u32 ns) {
    if (in_runtime() || !(Ftlx::dyn.active() )) return;
    if (!ns) ftlx_user_vars_.insert(g);
    CXX_FN(else if (Ftlx::keeps_names() && cxx()) ftlx_inline_vars_.insert(g), ftlx_var_ns_.try_emplace(g, ns);)
}

// The runtime function of that name. The library image holds back what the program doesn't mention: asks for it.
Func* Parser::ftlx_runtime(StringView name) {
    Func* f = runtime_func(name);
    if (f || !lx_.lib_load || !demand_records(interner().intern(name))) return f;
    return runtime_func(name);
}

// The variable that stands for a function in the relocations of static data: ftlx/fnptr/fn_number.h.
Var* Parser::ftlx_fn_var(i64 id) {
    usize k = usize(id - first_func_id);
    if (k >= ftlx_fn_vars_.size()) ftlx_fn_vars_.resize(func_by_id_.size(), nullptr);
    Var*& v = ftlx_fn_vars_[k];
    if (!v) {
        v = new_var(func_by_id_[k]->name, visible_func_type(func_by_id_[k]));
        v->global = true;
        prog_.ext.fn_vars[v] = k;
    }
    return v;
}

void Parser::ftlx_put_fn(Var* g, u32 off, i64 id) {
    std::erase_if(g->relocs(), [&](const Var::Reloc& r) { return r.offset == off; });
    std::memset(g->data().data() + off, 0, 8);
    g->relocs().push_back({off, -1, ftlx_fn_var(id), 0});
}

}
}
#ifdef FTLC_EXT_CXX
#include "ftlx/cxx/names.cpp"
#include "ftlx/cxx/templates.cpp"
#endif
