// What the plugin does to an executable (or a .o file) when all machine code is made.
#include "interop/object.cpp"
#include "interop/foreign.cpp"

namespace Ftl::Backend {
struct PluginExecutable {
    static void object(Executable& x, const char* path, int opt_level) {
        Ftlx::dyn.unit_level = opt_level;
        ftlx_write_object(*x.m_, x.s_->img, x.opts_.cxx, path);
    }
    static inline Optional<FtlxForeign> foreign;
    static void link(Executable& x) {
        x.m_->isa |= Ftlx::dyn.objects_isa;
        if (!Ftlx::dyn.objects_of_others.empty()) foreign.emplace(*x.m_).run();
    }
    static void code(Executable& x) {
        if (foreign) ftlx_foreign_text(x.s_->img, *x.m_, *foreign);
    }
};
}
