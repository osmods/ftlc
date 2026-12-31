// ftlc-ext: thread-locals of the program without a call, in functions from .o files. Included by ftlx/objects/object.inc.
// A .o file may become part of a library, so it asks for the address of a thread-local that other files have too:
//   66 48 8d 3d REL32     data16 lea SLOT(%rip), %rdi
//   66 66 48 e8 REL32     data16 data16 rex.W call __tls_get_addr
// That is the sequence the x86-64 ABI has for this ("general dynamic"), made by ftlx_tls_call for the slots marked tls_direct, and it is that long
// so that the link of a program can put in its place, as other linkers do ("local exec"):
//   64 48 8b 04 25 0      mov %fs:0, %rax
//   48 8d 80 OFFSET32     lea OFFSET(%rax), %rax
// Not for every thread-local: a thread's first call for one of the program's runs the constructors of all it has (__ftl_x_tls_block in ext/rt/dl.c).

static void ftlx_tls_direct(IR::Module& m, const Vec<Function*>& fns, const Vec<Ftlx::Slot>& slots) {
    constexpr u8 lea[] = {0x66, 0x48, 0x8D, 0x3D}, call[] = {0x66, 0x66, 0x48, 0xE8};
    constexpr u8 direct[] = {0x64, 0x48, 0x8B, 0x04, 0x25, 0, 0, 0, 0, 0x48, 0x8D, 0x80};
    UnorderedMap<i32, i32> own;  // slot -> the thread-local, if the program has it
    for (const Ftlx::Slot& s : slots)
        if (s.kind == Ftlx::Slot::TlsOffset && s.own >= 0 && m.globals[s.global].tls_direct) own[s.global] = s.own;
    if (own.empty()) return;
    for (Function* f : fns) {
        FuncCode& c = *static_cast<FuncCode*>(f->code);
        UnorderedSet<usize> gone;
        for (SymReloc& r : c.abs) {
            if (r.is_string || r.tls || r.pool || r.local || r.code || !r.rel) continue;
            auto it = own.find(r.index);
            if (it == own.end()) continue;
            if (r.at < 4 || r.at + 12 > c.a.code.size()) continue;
            u8* at = c.a.code.data() + r.at - 4;
            if (std::memcmp(at, lea, 4) || std::memcmp(at + 8, call, 4)) continue;
            std::memcpy(at, direct, sizeof direct);
            gone.insert(r.at + 8);
            r = {r.at + 8, it->second, 0, false};
            r.tls = true;
        }
        if (gone.empty()) continue;
        const usize before = c.calls.size();
        erase_if(c.calls, [&](const CallFix& x) { return gone.contains(x.at); });
        if (before - c.calls.size() != gone.size()) fatal("internal: '{}': a thread-local's address without its call", f->name);
    }
}
