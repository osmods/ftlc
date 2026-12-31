// ftlc-ext: included in ir/licm.cpp. The address of a function (a slot of ftlx/fnptr/lower.inc) never changes, whatever a loop's calls write.
// Upstream asks only what the loop may write, so the addresses would stay in every loop that has a call through a pointer left.
// (Not all read-only data: a const volatile object must be read each time.)
static bool ftlx_address_load(const Module& m, const Inst* load) {
    if (!Ftlx::real_fnptr) return false;
    const Inst* a = load->ops[0];
    return a->op == Op::GlobalAddr && a->imm >= 0 && usize(a->imm) < m.globals.size() && m.globals[a->imm].fn_address;
}
