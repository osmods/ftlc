// ftlc-ext, lowering: included in ir/lower.cpp before class Lowerer (namespace Ftl::IR, unnamed).
// A slot global per function whose address is taken holds that address. Slots and functions' addresses in static data get a
// relocation with neither string nor global: its addend is the index in ModuleExt::fns, or -1 for a word described by
// ModuleExt::slots. The optimizer does not fold loads of such words.

static i32 ftlx_new_slot(Module& mod, String name, u32 size) {
    Global& g = mod.globals.emplace_back();
    g.name = std::move(name);
    g.data.assign(size, 0);
    g.size = size, g.align = 8, g.zero = false;
    return i32(mod.globals.size()) - 1;
}
static void ftlx_fill(Module& mod, i32 g, u32 offset, Ftlx::Slot::Kind kind, String symbol, i32 own = -1, i64 addend = 0) {
    mod.globals[g].readonly = false;
    std::fill_n(mod.globals[g].data.begin() + offset, 8, 0);  // (null if nobody fills it in)
    mod.globals[g].relocs.push_back({offset, -1, -1, -1});
    const bool optional = mod.ext.optional.contains(symbol);
    mod.ext.slots.push_back({std::move(symbol), addend, g, offset, own, kind, optional});
}

static void ftlx_variables(Module& mod, const Program& prog) {
    using Ftlx::Slot;
    const Ftlx::ProgramExt& x = prog.ext;
    usize n = mod.globals.size();
    UnorderedMap<i64, const String*> outside;
    UnorderedSet<i64> plain;
    if (Ftlx::dyn.unit)
        for (const Var* v : x.plain_tls) plain.insert(v->id);
    for (const auto& [v, name] : x.var_imports) outside[v->id] = &name;
    // A program may hold the only copy of a variable the library exports: the library reaches it through its symbol too.
    if (Ftlx::dyn.shared)
        for (const auto& [name, v] : x.var_exports)
            if (!v->tls || x.shared_tls.contains(v)) outside[v->id] = &name;
    for (const auto& [v, f] : x.var_calls) mod.ext.var_call[v->id] = f;
    for (usize i = 0; i < n; ++i) {
        for (usize k = 0; k < mod.globals[i].relocs.size(); ++k) {
            Global::Reloc r = mod.globals[i].relocs[k];
            auto it = r.global_index >= 0 ? outside.find(r.global_index) : outside.end();
            if (it == outside.end()) continue;
            mod.globals[i].relocs.erase(mod.globals[i].relocs.begin() + isize(k--));
            ftlx_fill(mod, i32(i), r.offset, Slot::Address, *it->second, -1, r.addend);
        }
        if (mod.globals[i].name == "__ftl_x_self") {
            ftlx_fill(mod, i32(i), 0, Slot::SelfDynamic, "");
            ftlx_fill(mod, i32(i), 8, Slot::SelfAddress, "");
            ftlx_fill(mod, i32(i), 16, Slot::SelfTls, "");
        }
        auto it = outside.find(i64(i));
        bool imported = it != outside.end(), tls = mod.globals[i].tls;
        if (!imported && !(tls && Ftlx::dyn.shared)) continue;
        String symbol = imported ? *it->second : String();
        i32 s = ftlx_new_slot(mod, "__ftlx_var." + mod.globals[i].name, tls ? 16 : 8);
        (tls ? mod.ext.tls_slot : mod.ext.var_slot)[i64(i)] = s;
        if (tls) {
            OBJ_NOTE(mod.globals[s].tls_direct = plain.contains(i64(i)))
            ftlx_fill(mod, s, 0, Slot::TlsModule, symbol, imported ? -1 : i32(i));
            ftlx_fill(mod, s, 8, Slot::TlsOffset, symbol, imported ? -1 : i32(i));
        } else {
            ftlx_fill(mod, s, 0, Slot::Address, symbol);
        }
    }
    if (x.frames) mod.ext.frames.push_back(x.frames->id);
    // Exported variables are written from outside: a table that is always linked holds their addresses.
    if (x.var_exports.empty()) return;
    const i32 keep = mod.ext.keep = ftlx_new_slot(mod, "__ftlx_keep", u32(8 * x.var_exports.size()));
    u32 at = 0;
    for (const auto& [name, v] : x.var_exports) {
        mod.ext.var_exports.push_back({name, v->id});
        if (!v->tls) mod.globals[keep].relocs.push_back({at, -1, v->id, 0});
        at += 8;
    }
}

static void ftlx_data(Module& mod, const Program& prog, Vec<Func*>& roots) {
    if (!Ftlx::real_fnptr) return;
    const Ftlx::ProgramExt& x = prog.ext;
    mod.ext.optional = x.optional;
    usize n = x.fns.size();
    UnorderedSet<Func*> seen;
    for (usize i = 0; i < mod.globals.size(); ++i) {
        Vec<Pair<u32, usize>> imports;
        for (const Global::Reloc& r : mod.globals[i].relocs) {
            if (r.string_index >= 0 || r.global_index >= 0) continue;
            usize k = usize(r.addend);
            if (k >= n) fatal(SrcLoc{}, "internal: the address of an unknown function in '{}'", mod.globals[i].name);
            if (x.imports.contains(x.fns[k])) imports.push_back({r.offset, k});
            else if (seen.insert(x.fns[k]).second) roots.push_back(x.fns[k]);
        }
        if (imports.empty()) continue;
        std::erase_if(mod.globals[i].relocs, [&](const Global::Reloc& r) {
            return r.string_index < 0 && r.global_index < 0 && x.imports.contains(x.fns[usize(r.addend)]);
        });
        for (auto [offset, k] : imports) ftlx_fill(mod, i32(i), offset, Ftlx::Slot::Address, x.imports.find(x.fns[k])->second);
    }
    if (Ftlx::dyn.active()) ftlx_variables(mod, prog);
    mod.ext.start = x.start;
    mod.ext.weak = x.weak, mod.ext.hidden = x.hidden;
    OBJ_NOTE(if (Ftlx::dyn.unit) mod.ext.inside = ftlx_compiled_in(prog))
    if (x.start >= 0 && seen.insert(x.fns[usize(x.start)]).second) roots.push_back(x.fns[usize(x.start)]);
    for (const auto& [name, k] : x.exports) {
        mod.ext.exports.push_back({name, k});
        if (seen.insert(x.fns[k]).second) roots.push_back(x.fns[k]);
    }
    mod.ext.slot0 = i32(mod.globals.size());
    for (usize k = 0; k < n; ++k) {
        i32 s = ftlx_new_slot(mod, "__ftlx_fn." + String(interner().name(x.fns[k]->name)), 8);
        if (auto it = x.imports.find(x.fns[k]); it != x.imports.end()) ftlx_fill(mod, s, 0, Ftlx::Slot::Address, it->second);
        // (read-only: the optimizer may then load it once, before a loop)
        else mod.globals[s].relocs.push_back({0, -1, -1, i64(k)}), mod.globals[s].readonly = mod.globals[s].fn_address = true;
    }
}

// These functions are entered from outside: listed as called by the asm of main (or of the exit function), they stay
// reachable and keep their arguments. The alignment keeps two of them from sharing one address.
static void ftlx_entries(Module& mod, const Program& prog, auto irf_of) {
    if (!Ftlx::real_fnptr) return;
    const Vec<Func*>& fns = prog.ext.fns;
    mod.ext.fns.assign(fns.size(), nullptr);
    Vec<AsmFix> fixes;
    UnorderedSet<Function*> seen;
    for (usize k = 0; k < fns.size(); ++k) {
        auto import = prog.ext.imports.find(fns[k]);
        const bool imported = import != prog.ext.imports.end();
        if (imported && (!Ftlx::dyn.unit || prog.ext.marshalled.contains(fns[k]))) continue;
        Function* f = irf_of(fns[k]);
        if (imported) {  // (stays a function that is called: the link replaces it by the real one)
            if (!f || f->blocks.empty() || !seen.insert(f).second) continue;
            f->attrs |= FnAttr::NoInline, f->always_inline = false;
            mod.ext.imports.push_back({f, import->second});
            fixes.push_back({f, 0, 0, -1, 'j'});
            continue;
        }
        mod.ext.fns[k] = f;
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
