// .o files with machine code: the module as it is when all of that is made.

namespace Ftl::Backend {
namespace {

struct PluginFuncGen : FuncGen {
    bool tls_address(const Inst* i) const {  // (never a jump at the function's end: linkers know the call only)
#if defined(FTL_ARCH_A64)
        const bool pie_ = pie_output || Ftlx::apple;
#endif
        return pie_ && !Ftlx::windows && i->callee && i->ops.size() == 1 && i->ops[0]->op == Op::GlobalAddr
            && ext(mod_).tls_direct.contains(i32(i->ops[0]->imm));
    }
    bool tls_call(const Inst* i);
};
#if defined(FTL_ARCH_A64)
// The code of a file with what it refers to, as the writer for x86-64 has it.
struct Image {
    struct {
        Vec<u8> code;
    } a;
    LinkImage link;
    void append(Function* f, const FuncCode& c) {
        const usize base = a.code.size();
        f->text_pos = isize(base);
        const u8* const bytes = reinterpret_cast<const u8*>(c.a.code.data());
        a.code.insert(a.code.end(), bytes, bytes + c.a.code.size() * 4);
        for (const DataFix& d : c.data)
            link.relocs.push_back({u32(base + d.at), d.kind, d.is_string,
                d.index < 0 && !d.is_string ? f->local_const_globals[usize(-1 - d.index)] : d.index, d.addend});
        for (const CallFix& x : c.calls)
            link.relocs.push_back({u32(base + x.at), RelocKind::A64Call26, false, -1, 0, x.target});
        if (!c.code_words.empty()) fatal("internal: absolute addresses in the code of an object file");
    }
};
static u32 code_align(const FuncCode&) { return 16; }
#else
static u32 code_align(const FuncCode& c) { return c.line_aligned ? 64 : 16; }
#endif
static usize code_size(const Function* f) {
    const auto& code = static_cast<const FuncCode*>(f->code)->a.code;
    return code.size() * sizeof code[0];
}

#include "interop/objects/elf.cpp"
#if defined(FTL_ARCH_A64)
#include "interop/objects/code_arm64.cpp"
#include "interop/objects/macho.cpp"
#else
#include "interop/objects/code_x64.cpp"
#if defined(FTL_OS_WINDOWS)
#include "interop/objects/coff.cpp"
#endif
#endif

// Follows all references from the functions in `work` and the globals in `data` (marked in `live`): `work` gets every
// function reached.
static void add_reachable(IR::Module& m, Vec<Function*>& work, Vec<u8>& live, Vec<i32>& data) {
    UnorderedSet<const Function*> seen(work.begin(), work.end());
    auto reach_global = [&](i32 g) {
        if (g >= 0 && !live[g]) live[g] = 1, data.push_back(g);
    };
    auto reach = [&](Function* f) {
        if (f && seen.insert(f).second) work.push_back(f);
    };
    for (usize i = 0; i < work.size() || !data.empty();) {
        if (!data.empty()) {
            for (const Global::Reloc& r : m.globals[take_back(data)].relocs)
                if (r.global_index >= 0) reach_global(r.global_index);
                else if (r.string_index < 0 && r.addend >= 0) reach(ext(m).fns[usize(r.addend - Ftlx::first_fn)]);
            continue;
        }
        if (const Function* f = work[i++]; f->code) references(work[i - 1], reach_global, reach);
        else if (!target_host_function(f->name) && !m.host_imports.contains(f)) fatal("internal: no machine code for '{}'", f->name);
    }
    for (const Ftlx::Slot& s : ext(m).slots)
        if (s.own >= 0 && live[s.global]) live[s.own] = 1;  // (a thread-local has no relocations of its own)
}

void write_object(IR::Module& m, Image& img, bool cxx, const char* path) {
    // What can be used from outside, and what that uses.
    Vec<Function*> funcs{m.main};
    Vec<u8> live(m.globals.size(), 0);
    Vec<i32> data;
    for (const auto& [name, k] : ext(m).exports)
        if (Function* f = ext(m).fns[k]; f && !contains(funcs, f)) funcs.push_back(f);
    for (const auto& [name, g] : ext(m).var_exports)
        if (!live[g]) live[g] = 1, data.push_back(g);
    for (i32 g : ext(m).frames)
        if (!live[g]) live[g] = 1, data.push_back(g);
    add_reachable(m, funcs, live, data);
    erase_if(ext(m).slots, [&](const Ftlx::Slot& s) { return !live[s.global]; });
    img.link.pie = true;
    Ftlx::ObjectOut info;
    Ftlx::ObjectHead{String(ftlc_public_version) + (cxx && Ftlx::itanium ? "-gnu" : ""), ext(m).inside, m.isa, cxx != 0,
        Ftlx::dyn.system, Ftlx::dyn.unit_level}
        .write(info);
#if defined(FTL_ARCH_A64)
    if (Ftlx::apple) return MachObject{{m, img, funcs, live, info.s}}.run(path);
#endif
#if defined(FTL_OS_WINDOWS)
    return CoffObject{{m, img, funcs, live, info.s}}.run(path);
#endif
    ElfObject{m, img, funcs, live, info.s}.run(path);
}

}
}
