#pragma once
// Lowering: where functions and variables of other files are found.
#include "interop/parser.h"

namespace Ftl::IR {
inline Ftlx::ModuleExt& ext(const Module& m) { return m.plugin.as<Ftlx::ModuleExt>(); }
#if !defined(FTL_ARCH_A64)
// SysV's class of each eightbyte of a type of at most 16 bytes, as Ftlx::Cls*: the first in the low 4 bits.
u32 sysv_classes(const Type* t) {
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
#endif
namespace {
// A slot global per function whose address is taken holds that address. Slots and functions' addresses in static data
// get a relocation with neither string nor global: its addend is Ftlx::first_fn + the index in ModuleExt::fns, or -1
// for a word described by ModuleExt::slots. The optimizer does not fold loads of such words.

static i32 add_slot(Module& mod, String name, u32 size) {
    Global& g = mod.globals.emplace_back();
    g.name = std::move(name);
    g.data.assign(size, 0);
    g.size = size, g.align = 8, g.zero = false;
    return i32(mod.globals.size()) - 1;
}
static void fill_slot(
    Module& mod, i32 g, u32 offset, Ftlx::Slot::Kind kind, String symbol, i32 own = -1, i64 addend = 0) {
    mod.globals[g].readonly = false;
    std::fill_n(mod.globals[g].data.begin() + offset, 8, 0);  // (null if nobody fills it in)
    mod.globals[g].relocs.push_back({offset, -1, -1, -1});
    const bool optional = ext(mod).optional.contains(symbol);
    ext(mod).slots.push_back({std::move(symbol), addend, g, offset, own, kind, optional});
}

static void variables(Module& mod, const Program& prog) {
    using Ftlx::Slot;
    const Ftlx::ProgramExt& x = ext(prog);
    usize n = mod.globals.size();
    UnorderedMap<i64, const String*> outside;
    UnorderedSet<i64> plain, defined_tls;
    if (Ftlx::dyn.unit)
        for (const Var* v : x.plain_tls) plain.insert(v->id);
    for (const auto& [v, name] : x.var_imports) outside[v->id] = &name;
    // A program may hold the only copy of a variable the library exports: the library reaches it through its symbol
    // too.
    if (Ftlx::dyn.shared && (!Ftlx::windows || Ftlx::dyn.unit))
        for (const auto& [name, v] : x.var_exports)
            if (!v->tls || x.shared_tls.contains(v)) outside[v->id] = &name, v->tls ? void(defined_tls.insert(v->id)) : void();
    for (const auto& [v, f] : x.var_calls) ext(mod).var_call[v->id] = f;
    for (usize i = 0; i < n; ++i) {
        for (usize k = 0; k < mod.globals[i].relocs.size(); ++k) {
            Global::Reloc r = mod.globals[i].relocs[k];
            auto it = r.global_index >= 0 ? outside.find(r.global_index) : outside.end();
            if (it == outside.end()) continue;
            mod.globals[i].relocs.erase(mod.globals[i].relocs.begin() + isize(k--));
            fill_slot(mod, i32(i), r.offset, Slot::Address, *it->second, -1, r.addend);
        }
        if (mod.globals[i].name == "__ftl_x_self") {
            fill_slot(mod, i32(i), 0, Slot::SelfDynamic, "");
            fill_slot(mod, i32(i), 8, Slot::SelfAddress, "");
            fill_slot(mod, i32(i), 16, Slot::SelfTls, "");
        }
        auto it = outside.find(i64(i));
        bool imported = it != outside.end(), tls = mod.globals[i].tls;
        if (!imported && !(tls && (Ftlx::dyn.shared || Ftlx::apple))) continue;
        String symbol = imported ? *it->second : String();
        // macOS: a descriptor {function, its data, the place}, or the address of another file's.
        if (Ftlx::apple && tls && !Ftlx::dyn.unit) {
            if (ext(mod).var_call.contains(i64(i))) continue;
            if (!imported || defined_tls.contains(i64(i))) {
                const i32 s = ext(mod).descriptors[i64(i)] = add_slot(mod, "__ftlx_thread." + mod.globals[i].name, 24);
                fill_slot(mod, s, 0, Slot::Address, "_tlv_bootstrap");
                fill_slot(mod, s, 16, Slot::TlsOffset, "", i32(i));
                ext(mod).tls_slot[i64(i)] = s;
            }
            if (imported) {
                const i32 s = ext(mod).tls_slot[i64(i)] = add_slot(mod, "__ftlx_var." + mod.globals[i].name, 8);
                fill_slot(mod, s, 0, Slot::Address, symbol);
            }
            continue;
        }
        i32 s = add_slot(mod, "__ftlx_var." + mod.globals[i].name, tls ? 16 : 8);
        (tls ? ext(mod).tls_slot : ext(mod).var_slot)[i64(i)] = s;
        if (tls) {
            if (plain.contains(i64(i)) || Ftlx::dyn.system) ext(mod).tls_direct.insert(s);
            fill_slot(mod, s, 0, Slot::TlsModule, symbol, imported ? -1 : i32(i));
            fill_slot(mod, s, 8, Slot::TlsOffset, symbol, imported ? -1 : i32(i));
        } else {
            fill_slot(mod, s, 0, Slot::Address, symbol);
        }
    }
    if (x.frames) ext(mod).frames.push_back(x.frames->id);
    // Exported variables are written from outside: a table that is always linked holds their addresses.
    if (x.var_exports.empty()) return;
    const i32 keep = ext(mod).keep = add_slot(mod, "__ftlx_keep", u32(8 * x.var_exports.size()));
    u32 at = 0;
    for (const auto& [name, v] : x.var_exports) {
        ext(mod).var_exports.push_back({name, v->id});
        if (!v->tls) mod.globals[keep].relocs.push_back({at, -1, v->id, 0});
        at += 8;
    }
}

// A weak function that nobody defined has no address.
static void undefined_weak(Module& mod, const Program& prog) {
    auto none = [](const Func* f) {
        while (f->link) f = f->link;
        return !f->body;
    };
    for (auto& [f, g] : prog.weak_addrs)
        if (none(f)) mod.globals[g->id].relocs.clear();
    for (auto& [g, off, f] : prog.weak_inits)
        if (none(f)) std::erase_if(mod.globals[g->id].relocs, [&](const Global::Reloc& r) { return r.offset == off; });
}

static void module_data(Module& mod, Program& prog) {
    if (!Ftlx::fn_addresses) return;
    undefined_weak(mod, prog);
    Vec<Func*>& roots = prog.roots;
    const Ftlx::ProgramExt& x = ext(prog);
    ext(mod).optional = x.optional;
    usize n = x.fns.size();
    UnorderedSet<Func*> seen;
    for (usize i = 0; i < mod.globals.size(); ++i) {
        Vec<Pair<u32, usize>> imports;
        for (const Global::Reloc& r : mod.globals[i].relocs) {
            if (r.string_index >= 0 || r.global_index >= 0) continue;
            usize k = usize(r.addend - Ftlx::first_fn);
            if (k >= n) fatal(SrcLoc{}, "internal: the address of an unknown function in '{}'", mod.globals[i].name);
            if (x.imports.contains(x.fns[k])) imports.push_back({r.offset, k});
            else if (seen.insert(x.fns[k]).second) roots.push_back(x.fns[k]);
        }
        if (imports.empty()) continue;
        std::erase_if(mod.globals[i].relocs, [&](const Global::Reloc& r) {
            return r.string_index < 0 && r.global_index < 0
                && x.imports.contains(x.fns[usize(r.addend - Ftlx::first_fn)]);
        });
        for (auto [offset, k] : imports)
            fill_slot(mod, i32(i), offset, Ftlx::Slot::Address, x.imports.find(x.fns[k])->second);
    }
    if (Ftlx::dynamic_image) variables(mod, prog);
    ext(mod).start = x.start;
    ext(mod).weak = x.weak, ext(mod).hidden = x.hidden, ext(mod).two_in_one = x.two_in_one;
    if (Ftlx::dyn.unit) ext(mod).inside = compiled_in(prog);
    if (x.start >= 0 && seen.insert(x.fns[usize(x.start)]).second) roots.push_back(x.fns[usize(x.start)]);
    for (const auto& [name, k] : x.exports) {
        ext(mod).exports.push_back({name, k});
        if (seen.insert(x.fns[k]).second) roots.push_back(x.fns[k]);
    }
    ext(mod).slot0 = i32(mod.globals.size());
    for (usize k = 0; k < n; ++k) {
        i32 s = add_slot(mod, "__ftlx_fn." + String(interner().name(x.fns[k]->name)), 8);
        if (auto it = x.imports.find(x.fns[k]); it != x.imports.end())
            fill_slot(mod, s, 0, Ftlx::Slot::Address, it->second);
        // (read-only: the optimizer may then load it once, before a loop)
        else mod.globals[s].relocs.push_back({0, -1, -1, Ftlx::first_fn + i64(k)}), mod.globals[s].readonly = true;
    }
}

// These functions are entered from outside: listed as called by the asm of main (or of the exit function), they stay
// reachable and keep their arguments. The alignment keeps two of them from sharing one address.
// Apple's ARM64 ABI: constructors and destructors return 'this', and clang's code takes it from there.
static void return_this(const Program& prog, const std::function<Function*(const Func*)>& irf_of) {
    for (const Func* f : prog.funcs) {
        if (!Ftlx::gives_this(ext(prog), f)) continue;
        Function* irf = irf_of(f);
        if (!irf || irf->blocks.empty() || irf->ret_ty != Ty::None) continue;
        Inst* self = nullptr;
        for (Inst* i : irf->blocks[0]->insts)
            if (i->op == Op::Arg && i->imm == 0) self = i;
        if (!self) continue;
        irf->ret_ty = self->ty;
        for (Block* b : irf->blocks)
            if (Inst* t = b->terminator(); t && t->op == Op::Ret) t->ops.push_back(self);
    }
}

static void entries(Module& mod, const Program& prog, const std::function<Function*(const Func*)>& irf_of) {
    if (Ftlx::apple && Ftlx::itanium) return_this(prog, irf_of);
    if (!Ftlx::fn_addresses) return;
    const Vec<Func*>& fns = ext(prog).fns;
    ext(mod).fns.assign(fns.size(), nullptr);
    Vec<AsmFix> fixes;
    UnorderedSet<Function*> seen;
    for (usize k = 0; k < fns.size(); ++k) {
        auto import = ext(prog).imports.find(fns[k]);
        const bool imported = import != ext(prog).imports.end();
        if (imported && (!Ftlx::dyn.unit || ext(prog).marshalled.contains(fns[k]))) continue;
        Function* f = irf_of(fns[k]);
        if (imported) {  // (stays a function that is called: the link replaces it by the real one)
            if (!f || f->blocks.empty() || !seen.insert(f).second) continue;
            f->attrs |= FnAttr::NoInline, f->always_inline = false;
            ext(mod).imports.push_back({f, import->second});
            fixes.push_back({f, 0, 0, -1, 'j'});
            continue;
        }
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
    // The address of a variable of another module, or of a thread-local of a shared library; null for all others.
    Inst* outside_addr(i64 id) {
        const Ftlx::ModuleExt& x = ext(sh_.mod);
        if (auto it = x.var_call.find(id); it != x.var_call.end()) {
            names_addr_ = true;
            Inst* c = emit(Op::Call, ptr_ty);
            c->callee = func_of(it->second);
            return c;
        }
        auto pair_at = x.tls_slot.find(id);
        if (pair_at == x.tls_slot.end() && !x.var_slot.contains(id)) return nullptr;
        names_addr_ = true;
        Inst* g = emit(Op::GlobalAddr, ptr_ty);
        if (pair_at != x.tls_slot.end()) {
            g->imm = pair_at->second;
            if (Ftlx::apple && sh_.mod.globals[usize(pair_at->second)].size == 8) {
                g = emit(Op::Load, ptr_ty, {g});
                g->mem = ptr_ty;
            }
            Inst* c = emit(Op::Call, ptr_ty, {g});
            c->callee = func_of(ext(prog_).tls_get_addr);
            return c;
        }
        g->imm = x.var_slot.find(id)->second;
        Inst* p = emit(Op::Load, ptr_ty, {g});
        p->mem = ptr_ty;
        return p;
    }
    // The slot that holds a function's address is loaded.
    Inst* function_addr(i64 id, const Type* t) {
        const auto& fns = ext(prog_).fns;
        const usize k = usize(id - Ftlx::first_fn);
        if (Ftlx::two_words(t))
            if (auto it = ext(prog_).member_slots.find(k); it != ext(prog_).member_slots.end())
                return iconst(it->second, Ty::I64);
        if (k >= fns.size()) fatal(SrcLoc{}, "internal: the address of an unknown function");
        if (!ext(prog_).imports.contains(fns[k])) func_of(fns[k]);
        Inst* p = emit(Op::Load, Ty::I64, {global_addr(ext(sh_.mod).slot0 + i64(k))});
        p->mem = Ty::I64;
        return p;
    }

    // -fabi=gnu, pointers to member functions (Ftlx::two_words): g++'s two words into the one value and back. A
    // distance that doesn't fit stops the program. That the function is virtual is said by the first word's lowest bit;
    // on ARM64 by the second's, with the distance above it.
    Inst* load_member_pointer(Inst* addr) {
        Inst* fn = load(Types::long_type, addr);
        Inst* add = load(Types::long_type, offset(addr, 8));
        if (Ftlx::arm64) {
            fn = emit(Op::Add, Ty::I64, {fn, emit(Op::And, Ty::I64, {add, iconst(1, Ty::I64)})});
            add = emit(Op::Sar, Ty::I64, {add, iconst(1, Ty::I64)});
        }
        Inst* high = emit(Op::Shl, Ty::I64, {add, iconst(48, Ty::I64)});
        Inst* null = emit(Op::Eq, Ty::I32, {fn, iconst(0, Ty::I64)});
        Block *bad = new_block(), *good = new_block();
        cond_br(emit(Op::And, Ty::I32,
                    {emit(Op::Ne, Ty::I32, {emit(Op::Sar, Ty::I64, {high, iconst(48, Ty::I64)}), add}),
                        emit(Op::Xor, Ty::I32, {null, iconst(1, Ty::I32)})}),
            bad, good);
        set_block(bad);
        emit(Op::Syscall, Ty::I64)->imm = asm_imm(AsmOp::Trap);
        emit(Op::Unreachable, Ty::None);
        set_block(good);
        return emit(Op::Select, Ty::I64, {null, iconst(0, Ty::I64), emit(Op::Or, Ty::I64, {fn, high})});
    }
    // A pointer to a member in memory: of a function as above, of data one less than FTLC's value.
    Inst* load_gnu(const Type* t, Inst* addr, u8 tb, bool vol) {
        if (Ftlx::two_words(t)) return load_member_pointer(addr);
        if (!Ftlx::data_member(t)) fatal("internal: a pointer to a member of an unknown kind");
        return emit(Op::Add, Ty::I64, {load(Types::long_type, addr, tb, vol), iconst(1, Ty::I64)});
    }
    void store_gnu(const Type* t, Inst* addr, Inst* v, u8 tb, bool vol) {
        if (Ftlx::two_words(t) && Ftlx::arm64) {
            Inst* is_virtual = emit(Op::And, Ty::I64, {v, iconst(1, Ty::I64)});
            store(Types::long_type, addr, emit(Op::And, Ty::I64, {v, iconst((i64{1} << 48) - 2, Ty::I64)}));
            Inst* twice =
                emit(Op::Shl, Ty::I64, {emit(Op::Sar, Ty::I64, {v, iconst(48, Ty::I64)}), iconst(1, Ty::I64)});
            return store(Types::long_type, offset(addr, 8), emit(Op::Or, Ty::I64, {twice, is_virtual}));
        }
        if (Ftlx::two_words(t)) {
            store(Types::long_type, addr, emit(Op::And, Ty::I64, {v, iconst((i64{1} << 48) - 1, Ty::I64)}));
            return store(Types::long_type, offset(addr, 8), emit(Op::Sar, Ty::I64, {v, iconst(48, Ty::I64)}));
        }
        if (!Ftlx::data_member(t)) fatal("internal: a pointer to a member of an unknown kind");
        store(Types::long_type, addr, emit(Op::Sub, Ty::I64, {v, iconst(1, Ty::I64)}), tb, vol);
    }
    // Pointers to data members in what was just set to zero: null is -1.
    void null_members(Inst* addr, const Type* t) {
        Ftlx::each_data_member(
            t, 0, [&](u64 at) { store(Types::long_type, offset(addr, u32(at)), iconst(-1, Ty::I64)); });
    }
};

// The address of a function of this program never changes, whatever a loop's calls write.
// (Not all read-only data: a const volatile object must be read each time.)
bool address_load(const Module& m, const Inst* load) {
    const Inst* a = load->ops[0];
    if (a->op != Op::GlobalAddr) return false;
    const i64 k = a->imm - ext(m).slot0;
    return k >= 0 && usize(k) < ext(m).fns.size() && m.globals[usize(a->imm)].readonly;
}

}
}
