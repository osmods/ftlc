// ftlc-ext: members of class Lowerer.
#ifdef FTLC_EXT_GNU
// -fabi=gnu, pointers to member functions (Ftlx::two_words): g++'s two words into the one value and back. A distance that doesn't fit stops the program.
Inst* ftlx_load_member(Inst* addr) {
    Inst* fn = load(Types::long_type, addr);
    Inst* add = load(Types::long_type, offset(addr, 8));
    Inst* high = emit(Op::Shl, Ty::I64, {add, iconst(48, Ty::I64)});
    Inst* null = emit(Op::Eq, Ty::I32, {fn, iconst(0, Ty::I64)});
    Block *bad = new_block(), *good = new_block();
    cond_br(emit(Op::And, Ty::I32, {emit(Op::Ne, Ty::I32, {emit(Op::Sar, Ty::I64, {high, iconst(48, Ty::I64)}), add}), emit(Op::Xor, Ty::I32, {null, iconst(1, Ty::I32)})}), bad, good);
    set_block(bad);
    emit(Op::Syscall, Ty::I64)->imm = asm_imm(AsmOp::Trap);
    emit(Op::Unreachable, Ty::None);
    set_block(good);
    return emit(Op::Select, Ty::I64, {null, iconst(0, Ty::I64), emit(Op::Or, Ty::I64, {fn, high})});
}
void ftlx_store_member(Inst* addr, Inst* v) {
    store(Types::long_type, addr, emit(Op::And, Ty::I64, {v, iconst((i64{1} << 48) - 1, Ty::I64)}));
    store(Types::long_type, offset(addr, 8), emit(Op::Sar, Ty::I64, {v, iconst(48, Ty::I64)}));
}
// A pointer to a member in memory: of a function as above, of data one less than upstream's value. (Out of line: load() and store() are called for every access.)
[[gnu::noinline]] Inst* ftlx_load_gnu(const Type* t, Inst* addr, u8 tb, bool vol) {
    if (Ftlx::two_words(t)) return ftlx_load_member(addr);
    if (!Ftlx::data_member(t)) fatal("internal: a pointer to a member of an unknown kind");
    return emit(Op::Add, Ty::I64, {load(Types::long_type, addr, tb, vol), iconst(1, Ty::I64)});
}
[[gnu::noinline]] void ftlx_store_gnu(const Type* t, Inst* addr, Inst* v, u8 tb, bool vol) {
    if (Ftlx::two_words(t)) return ftlx_store_member(addr, v);
    if (!Ftlx::data_member(t)) fatal("internal: a pointer to a member of an unknown kind");
    store(Types::long_type, addr, emit(Op::Sub, Ty::I64, {v, iconst(1, Ty::I64)}), tb, vol);
}
// Pointers to data members in what was just set to zero: null is -1.
void ftlx_null_members(Inst* addr, const Type* t) {
    if (!Ftlx::gnu) return;
    Ftlx::each_data_member(t, 0, [&](u64 at) { store(Types::long_type, offset(addr, u32(at)), iconst(-1, Ty::I64)); });
}
#endif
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
