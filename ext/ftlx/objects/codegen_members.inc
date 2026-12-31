// ftlc-ext: members of the code generator for x86-64 (arch/x64/codegen.cpp).
// The call for the address of a thread-local that a program's link may do without: as ftlx/objects/tls_direct.inc has it, in place of argument and call.
bool ftlx_tls_call(const Inst* i) {
    if (!pie_ || !i->callee || i->ops.size() != 1 || i->ops[0]->op != Op::GlobalAddr || i->ops[0]->imm < 0 ||
        !mod_.globals[i->ops[0]->imm].tls_direct)
        return false;
    MemRef slot;
    slot.sym = i32(i->ops[0]->imm);
    a_.byte(0x66);
    with_mem(slot, [&](const Mem& m) { a_.lea(RDI, m); });
    a_.byte(0x66), a_.byte(0x66), a_.byte(0x48);
    out_.calls.push_back({a_.call(), i->callee});
    return true;
}
