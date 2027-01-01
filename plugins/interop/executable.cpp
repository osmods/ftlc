// What the plugin does to an executable when all machine code is made.
#include "interop/foreign.cpp"

namespace Ftl::Backend {
struct PluginExecutable {
    static inline Optional<FtlxForeign> foreign;
    static void link(Executable& x) {
        if (!Ftlx::dyn.objects_of_others.empty()) foreign.emplace(*x.m_).run();
    }
    static void code(Executable& x) {
        if (foreign) ftlx_foreign_text(x.s_->img, *x.m_, *foreign);
    }
};
}
