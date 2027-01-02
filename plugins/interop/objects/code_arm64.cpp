// What ARM64's machine code has in a .o file.

static constexpr u32 descriptor_load = 0xF9400001;  // ldr x1, [x0]

// The call for the address of a thread-local that a program's link may do without: a sequence of the ABI, as linkers
// know it, in place of argument and call. In a .o file it is the one with a descriptor, the only one that LLVM's linker
// takes; what ftlc links itself has the other (direct_tls in object_link/relocations_arm64.cpp).
bool PluginFuncGen::tls_call(const Inst* i) {
    if (!tls_address(i)) return false;
    const i32 slot = i32(i->ops[0]->imm);
    out_.data.push_back({u32(a_.pos()), slot, 0, false, RelocKind::A64AdrPage21});
    a_.ins(0x90000000u);  // adrp x0
    if (Ftlx::dyn.unit) {
        out_.data.push_back({u32(a_.pos()), slot, 0, false, RelocKind::A64Lo12});
        if (Ftlx::apple) {  // ldr x0, [x0]: where the descriptor is; ldr x16, [x0]; blr x16
            a_.ins(0xF9400000u), a_.ins(0xF9400010u), a_.ins(0xD63F0200u);
            return true;
        }
        a_.ins(descriptor_load);
        out_.data.push_back({u32(a_.pos()), slot, 0, false, RelocKind::A64Lo12});
        a_.ins(add_imm(1, 0, 0, 0));
        a_.ins(0xD63F0020u);  // blr x1
        a_.ins(mrs_tpidr(1)), a_.ins(add_reg(1, 0, 1, 0));
        return true;
    }
    out_.data.push_back({u32(a_.pos()), slot, 0, false, RelocKind::A64Lo12});
    a_.ins(add_imm(1, 0, 0, 0));
    out_.calls.push_back({u32(a_.pos()), i->callee});
    a_.ins(bl(0)), a_.ins(nop());
    return true;
}

// Calls global(number) and function(f) for what f's code refers to.
static void references(Function* f, auto global, auto function) {
    FuncCode& c = *static_cast<FuncCode*>(f->code);
    for (const DataFix& d : c.data)
        if (!d.is_string && d.index >= 0) global(d.index);
    for (i32 g : f->local_const_globals) global(g);
    for (CallFix& x : c.calls) function(x.target);
}

void ElfObject::code_relocations() {
    enum : u32 {
        AdrPage = 275, AddLow = 277, LoadLow8 = 278, Jump26 = 282, Call26 = 283, LoadLow16 = 284, LoadLow32 = 285,
        LoadLow64 = 286, LoadLow128 = 299, TlsGdPage = 513, TlsGdLow = 514,
        DescPage = 562, DescLoad = 563, DescAdd = 564, DescCall = 569
    };
    static constexpr u32 loads[] = {LoadLow8, LoadLow16, LoadLow32, LoadLow64, LoadLow128};
    auto word = [&](usize at) {
        u32 w;
        std::memcpy(&w, img.a.code.data() + at, 4);
        return w;
    };
    UnorderedSet<u32> descriptors;  // where such a sequence has its second and third instruction
    for (const Reloc& r : img.link.relocs) {
        const Place at = code(r.at);
        const u32 w = word(r.at);
        if (r.kind == RelocKind::A64Call26) {
            function(at, w >> 26 == 5 ? Jump26 : Call26, r.func, 0);
            continue;
        }
        if (r.kind != RelocKind::A64AdrPage21 && r.kind != RelocKind::A64Lo12) no_relocation(r);
        const bool page = r.kind == RelocKind::A64AdrPage21;
        if (!r.is_string && tls_slots.contains(r.index)) {  // (tls_call: the ABI's sequence)
            const u32 v = thread_local_symbol(r.index);
            if (page && word(r.at + 4) == descriptor_load) {
                descriptors.insert(r.at + 4), descriptors.insert(r.at + 8);
                relocate(at, DescPage, v, 0), relocate(code(r.at + 12), DescCall, v, 0);
            } else if (descriptors.contains(r.at)) {
                relocate(at, w == descriptor_load ? DescLoad : DescAdd, v, 0);
            } else {
                relocate(at, page ? TlsGdPage : TlsGdLow, v, 0);
            }
            continue;
        }
        if (!r.is_string) read_by_code.insert(r.index);
        const bool add = (w & 0x7f800000) == 0x11000000;
        relocate(at, page ? AdrPage : add ? AddLow : loads[a64_lo12_scale(w)],
            r.is_string ? string(r.index) : global_at[usize(r.index)], r.addend);
    }
}
