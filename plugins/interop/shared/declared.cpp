// Notes the global variables that other files may share.
#pragma once
// The parser's parts that both the libraries and incremental builds need: names of things, and the address of a
// function in static data.

namespace Ftl {
namespace {

void PluginParser::note_global(Var* g, bool is_inline) {
    if (Ftlx::dyn.unit && weak_definition()) ext().weak_vars_.insert(g);
    if (in_runtime()) {
        if (runtime_c_pos(pos_)) ext().rt_vars_.insert(g);
        else if (Ftlx::class_tables && !decl_internal_) ext().inline_vars_.insert(g), ext().std_vars_.insert(g);
    } else if (Ftlx::class_tables && cxx() && !decl_internal_ && (cur_ns_ || is_inline)) {
        ext().inline_vars_.insert(g);
        ext().var_ns_.try_emplace(g, cur_ns_);
    } else if (!decl_internal_ && !cur_ns_) {
        ext().user_vars_.insert(g);
    }
}

// A variable first named by an `extern` inside a function.
void PluginParser::note_extern(Var* g, u32 ns) {
    if (in_runtime()) return;
    if (!ns) ext().user_vars_.insert(g);
    else if (Ftlx::class_tables && cxx()) ext().inline_vars_.insert(g), ext().var_ns_.try_emplace(g, ns);
}

}
}
