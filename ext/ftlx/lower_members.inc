// ftlc-ext: members of class Lowerer.
#ifdef FTLC_EXT_DYNAMIC
// The address of a variable of another module, or of a thread-local of a shared library; null for all others.
Inst* ftlx_outside_addr(i64 id) {
    const Ftlx::ModuleExt& x = sh_.mod.ext;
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
        Inst* c = emit(Op::Call, ptr_ty, {g});
        c->callee = func_of(prog_.ext.tls_get_addr);
        return c;
    }
    g->imm = x.var_slot.find(id)->second;
    Inst* p = emit(Op::Load, ptr_ty, {g});
    p->mem = ptr_ty;
    return p;
}
#endif
