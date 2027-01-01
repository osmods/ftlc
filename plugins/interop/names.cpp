#pragma once
// The parser's parts that both the libraries and incremental builds need: names of things, and the address of a
// function in static data.

namespace Ftl {
namespace {

void PluginParser::ftlx_note_global(Var* g, bool is_inline) {
    if (Ftlx::dyn.unit && weak_definition()) ext().weak_vars_.insert(g);
    if (in_runtime()) {
        if (runtime_c_pos(pos_)) ext().rt_vars_.insert(g);
        else if (Plugin::class_tables && !decl_internal_) ext().inline_vars_.insert(g), ext().std_vars_.insert(g);
    } else if (Plugin::class_tables && cxx() && !decl_internal_ && (cur_ns_ || is_inline)) {
        ext().inline_vars_.insert(g);
        ext().var_ns_.try_emplace(g, cur_ns_);
    } else if (!decl_internal_ && !cur_ns_) {
        ext().user_vars_.insert(g);
    }
}

// A variable first named by an `extern` inside a function.
void PluginParser::ftlx_note_extern(Var* g, u32 ns) {
    if (in_runtime()) return;
    if (!ns) ext().user_vars_.insert(g);
    else if (Plugin::class_tables && cxx()) ext().inline_vars_.insert(g), ext().var_ns_.try_emplace(g, ns);
}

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
