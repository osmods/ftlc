#pragma once
// The runtime's functions by name, and the address of a function in static data.

namespace Ftl {
namespace {

// The runtime function of that name. The library image holds back what the program doesn't mention: asks for it.
Func* PluginParser::ftlx_runtime(StringView name) {
    Func* f = runtime_func(name);
    if (f || !lx_.lib_load || !demand_records(interner().intern(name))) return f;
    return runtime_func(name);
}

// The variable that stands for a function in the relocations of static data: interop.h.
Var* PluginParser::ftlx_fn_var(i64 id) {
    usize k = usize(id - first_func_id);
    if (k >= ext().fn_vars_.size()) ext().fn_vars_.resize(func_by_id_.size(), nullptr);
    Var*& v = ext().fn_vars_[k];
    if (!v) {
        v = new_var(func_by_id_[k]->name, visible_func_type(func_by_id_[k]));
        v->global = true;
        ext().fn_vars[v] = k;
    }
    return v;
}

void PluginParser::ftlx_put_fn(Var* g, u32 off, i64 id) {
    std::erase_if(g->relocs(), [&](const Var::Reloc& r) { return r.offset == off; });
    std::memset(g->data().data() + off, 0, 8);
    g->relocs().push_back({off, -1, ftlx_fn_var(id), 0});
}

}
}
