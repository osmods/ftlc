// .o files with machine code: the module as it is when all of that is made.

// Follows all references from the functions in `work` and the globals in `data` (marked in `live`): `work` gets every
// function reached. `stays` names the copy of a function that is used.
namespace Ftl::Backend {
namespace {

// The call for the address of a thread-local that a program's link may do without: the sequence of the x86-64 ABI, as
// every linker knows it (direct_tls in object_link/foreign.cpp), in place of argument and call.
struct PluginFuncGen : FuncGen {
    bool tls_address(const Inst* i) const {  // (never a jump at the function's end: linkers know the call only)
        return pie_ && i->callee && i->ops.size() == 1 && i->ops[0]->op == Op::GlobalAddr
            && ext(mod_).tls_direct.contains(i32(i->ops[0]->imm));
    }
    bool tls_call(const Inst* i) {
        if (!tls_address(i)) return false;
        MemRef slot;
        slot.sym = i32(i->ops[0]->imm);
        a_.byte(0x66);
        with_mem(slot, [&](const Mem& m) { a_.lea(RDI, m); });
        a_.byte(0x66), a_.byte(0x66), a_.byte(0x48);
        out_.calls.push_back({a_.call(), i->callee});
        return true;
    }
};

static void add_reachable(IR::Module& m, Vec<Function*>& work, Vec<u8>& live, Vec<i32>& data, auto stays) {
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
        Function* f = work[i++];
        FuncCode& c = *static_cast<FuncCode*>(f->code);
        for (SymReloc& r : c.abs)
            if (!r.is_string && !r.pool && !r.local && !r.code) reach_global(r.index);
        for (i32 g : f->local_const_globals) reach_global(g);
        for (CallFix& x : c.calls) reach(x.target = stays(x.target));
        for (Reloc& r : c.asm_calls) {
            if (!r.is_string) reach_global(r.index);
            if (r.func) reach(r.func = stays(r.func));
        }
        for (Function*& g : f->fnptr_table) reach(g = stays(g));
    }
    for (const Ftlx::Slot& s : ext(m).slots)
        if (s.own >= 0 && live[s.global]) live[s.own] = 1;  // (a thread-local has no relocations of its own)
}

#include "interop/objects/elf.cpp"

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
    add_reachable(m, funcs, live, data, [](Function* f) { return f; });
    erase_if(ext(m).slots, [&](const Ftlx::Slot& s) { return !live[s.global]; });
    img.link.pie = true;
    Ftlx::ObjectOut info;
    Ftlx::ObjectHead{String(ftlc_public_version) + (cxx && Ftlx::itanium ? "-gnu" : ""), ext(m).inside, m.isa, cxx != 0,
        Ftlx::dyn.system, Ftlx::dyn.unit_level}
        .write(info);
    ElfObject{m, img, funcs, live, info.s}.run(path);
}

}
}
