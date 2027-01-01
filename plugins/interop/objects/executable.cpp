// What the plugin does to an executable (or a .o file) when all machine code is made.
#include "interop/objects/object.cpp"
#include "interop/object_link/foreign.cpp"

namespace Ftl::Backend {
struct PluginExecutable {
    static void object(Executable& x, const char* path, int opt_level) {
        Ftlx::dyn.unit_level = opt_level;
        write_object(*x.m_, x.s_->img, x.opts_.cxx, path);
    }
    static inline Optional<ForeignLink> foreign;
    static void link(Executable& x) {
        x.m_->isa |= Ftlx::dyn.objects_isa;
        if (!Ftlx::dyn.objects_of_others.empty()) foreign.emplace(*x.m_).run();
    }
    static void code(Executable& x) {
        if (foreign) foreign_text(x.s_->img, *x.m_, *foreign);
    }
};
}
