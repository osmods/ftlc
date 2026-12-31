// ftlc-ext part A: included at the end of ir/lower.cpp, inside namespace Ftl::IR.
// SysV's class of each eightbyte of a type of at most 16 bytes, as Ftlx::Cls*: the first in the low 4 bits.
u32 ftlx_sysv_classes(const Type* t) {
    using enum SysvClass;
    SysvClass c[2] = {None, None};
    sysv_classify(t, 0, c);
    if (c[0] == SseUp) c[0] = Sse;
    if (c[1] == SseUp && c[0] != Sse) c[1] = Sse;
    auto of = [](SysvClass k) -> u32 {
        return k == Integer ? Ftlx::ClsInteger : k == Sse ? Ftlx::ClsSse : k == SseUp ? Ftlx::ClsSseUp
             : k == X87 ? Ftlx::ClsX87 : k == Memory ? Ftlx::ClsMemory : Ftlx::ClsNone;
    };
    return of(c[0]) | of(c[1]) << 4;
}
