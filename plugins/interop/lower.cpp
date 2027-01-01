#pragma once
// Lowering: where the address of a function is found.
#include "interop/parser.h"

namespace Ftl::IR {
inline Ftlx::ModuleExt& ext(const Module& m) { return m.plugin.as<Ftlx::ModuleExt>(); }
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
namespace {
// A slot global per function whose address is taken holds that address. Slots and functions' addresses in static data get a
// relocation with neither string nor global: its addend is the index in ModuleExt::fns, counted from Ftlx::first_fn. The optimizer does not fold loads of such words.

static i32 ftlx_new_slot(Module& mod, String name, u32 size) {
    Global& g = mod.globals.emplace_back();
    g.name = std::move(name);
    g.data.assign(size, 0);
    g.size = size, g.align = 8, g.zero = false;
    return i32(mod.globals.size()) - 1;
}
// A weak function that nobody defined has no address.
static void ftlx_undefined(Module& mod, const Program& prog) {
    auto none = [](const Func* f) {
        while (f->link) f = f->link;
        return !f->body;
    };
    for (auto& [f, g] : prog.weak_addrs)
        if (none(f)) mod.globals[g->id].relocs.clear();
    for (auto& [g, off, f] : prog.weak_inits)
        if (none(f)) std::erase_if(mod.globals[g->id].relocs, [&](const Global::Reloc& r) { return r.offset == off; });
}

static void ftlx_data(Module& mod, Program& prog) {
    if (!Plugin::fn_addresses) return;
    ftlx_undefined(mod, prog);
    Vec<Func*>& roots = prog.roots;
    const Ftlx::ProgramExt& x = ext(prog);
    usize n = x.fns.size();
    UnorderedSet<Func*> seen;
    for (const Global& g : mod.globals)
        for (const Global::Reloc& r : g.relocs) {
            if (r.string_index >= 0 || r.global_index >= 0) continue;
            const usize k = usize(r.addend - Ftlx::first_fn);
            if (k >= n) fatal(SrcLoc{}, "internal: the address of an unknown function in '{}'", g.name);
            if (seen.insert(x.fns[k]).second) roots.push_back(x.fns[k]);
        }
    ext(mod).slot0 = i32(mod.globals.size());
    for (usize k = 0; k < n; ++k) {
        i32 s = ftlx_new_slot(mod, "__ftlx_fn." + String(interner().name(x.fns[k]->name)), 8);
        // (read-only: the optimizer may then load it once, before a loop)
        mod.globals[s].relocs.push_back({0, -1, -1, Ftlx::first_fn + i64(k)}), mod.globals[s].readonly = true;
    }
}

// These functions are entered from outside: listed as called by the asm of main (or of the exit function), they stay
// reachable and keep their arguments. The alignment keeps two of them from sharing one address.
static void ftlx_entries(Module& mod, const Program& prog, const std::function<Function*(const Func*)>& irf_of) {
    if (!Plugin::fn_addresses) return;
    const Vec<Func*>& fns = ext(prog).fns;
    ext(mod).fns.assign(fns.size(), nullptr);
    Vec<AsmFix> fixes;
    UnorderedSet<Function*> seen;
    for (usize k = 0; k < fns.size(); ++k) {
        Function* f = irf_of(fns[k]);
        ext(mod).fns[k] = f;
        if (!f || !seen.insert(f).second) continue;
        f->align = max(f->align, 32u);
        fixes.push_back({f, 0, 0, -1, 'j'});
    }
    Function* key = mod.main;
    for (Function* f : mod.funcs)
        if (!key && f->name == "__ftl_exit") key = f;
    if (fixes.empty() || !key) return;
    if (!mod.asm_fixes) mod.asm_fixes = std::make_unique<decltype(mod.asm_fixes)::element_type>();
    Vec<AsmFix>& to = (*mod.asm_fixes)[key];
    to.insert(to.end(), fixes.begin(), fixes.end());
}

struct PluginLowerer : Lowerer {
    // The slot that holds a function's address is loaded.
    Inst* ftlx_function_addr(i64 id) {
        const auto& fns = ext(prog_).fns;
        const usize k = usize(id - Ftlx::first_fn);
        if (k >= fns.size()) fatal(SrcLoc{}, "internal: the address of an unknown function");
        func_of(fns[k]);
        Inst* p = emit(Op::Load, Ty::I64, {global_addr(ext(sh_.mod).slot0 + i64(k))});
        p->mem = Ty::I64;
        return p;
    }
};

// The address of a function of this program never changes, whatever a loop's calls write.
// (Not all read-only data: a const volatile object must be read each time.)
bool ftlx_address_load(const Module& m, const Inst* load) {
    const Inst* a = load->ops[0];
    if (a->op != Op::GlobalAddr) return false;
    const i64 k = a->imm - ext(m).slot0;
    return k >= 0 && usize(k) < ext(m).fns.size() && m.globals[usize(a->imm)].readonly;
}

}
}
