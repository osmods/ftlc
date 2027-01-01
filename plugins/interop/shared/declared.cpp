// Notes the global variables that other files may share.
#pragma once
// The parser's parts that both the libraries and incremental builds need: names of things, and the address of a
// function in static data.

namespace Ftl {
namespace {

void PluginParser::note_global(Var* g) {
    if (Ftlx::dyn.unit && weak_definition()) ext().weak_vars_.insert(g);
    if (in_runtime()) {
        if (runtime_c_pos(pos_)) ext().rt_vars_.insert(g);
    } else if (!decl_internal_ && !cur_ns_) {
        ext().user_vars_.insert(g);
    }
}

// A variable first named by an `extern` inside a function.
void PluginParser::note_extern(Var* g, u32 ns) {
    if (in_runtime()) return;
    if (!ns) ext().user_vars_.insert(g);
}

}
}
