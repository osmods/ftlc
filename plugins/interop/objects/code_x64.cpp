// What x86-64's machine code has in a .o file.

// The call for the address of a thread-local that a program's link may do without: the sequence of the ABI, as every
// linker knows it (direct_tls in object_link/relocations_x64.cpp), in place of argument and call.
bool PluginFuncGen::tls_call(const Inst* i) {
    if (!tls_address(i)) return false;
    MemRef slot;
    slot.sym = i32(i->ops[0]->imm);
    a_.byte(0x66);
    with_mem(slot, [&](const Mem& m) { a_.lea(RDI, m); });
    a_.byte(0x66), a_.byte(0x66), a_.byte(0x48);
    out_.calls.push_back({a_.call(), i->callee});
    return true;
}

// Calls global(number) and function(f) for what f's code refers to.
static void references(Function* f, auto global, auto function) {
    FuncCode& c = *static_cast<FuncCode*>(f->code);
    for (SymReloc& r : c.abs)
        if (!r.is_string && !r.pool && !r.local && !r.code) global(r.index);
    for (i32 g : f->local_const_globals) global(g);
    for (CallFix& x : c.calls) function(x.target);
    for (Reloc& r : c.asm_calls) {
        if (!r.is_string) global(r.index);
        if (r.func) function(r.func);
    }
    for (Function*& g : f->fnptr_table) function(g);
}

void ElfObject::code_relocations() {
    enum : u32 { RelPc32 = 2, RelPlt32 = 4, RelTlsGd = 19 };
    UnorderedSet<u32> tls_calls;
    for (const Reloc& r : img.link.relocs) {
        const Place at = code(r.at);
        // (a distance inside of one piece is known)
        auto distance = [&](i64 to, u32 type, i64 addend) {
            const Place p = code(to);
            if (p.section != at.section) return relocate(at, type, p, addend);
            const i64 v = i64(p.at) + addend - i64(at.at);
            std::memcpy(img.a.code.data() + r.at, &v, type == RelPc64 ? 8 : 4);
        };
        switch (r.kind) {
            case RelocKind::CallRel32:
                if (tls_calls.contains(r.at)) relocate(at, RelPlt32, symbol("__tls_get_addr"), -4);
                else function(at, RelPlt32, r.func, -4);
                break;
            case RelocKind::Rel32:
                if (!r.is_string && tls_slots.contains(r.index)) {  // (tls_call: the ABI's sequence)
                    relocate(at, RelTlsGd, thread_local_symbol(r.index), -4);
                    tls_calls.insert(r.at + 8);
                } else {
                    if (!r.is_string) read_by_code.insert(r.index);
                    relocate(at, RelPc32, r.is_string ? string(r.index) : global_at[usize(r.index)], r.addend - 4);
                }
                break;
            case RelocKind::CallRel32Off: distance(r.func->text_pos, RelPc32, r.addend - 4); break;
            case RelocKind::TableRel32: distance(r.func->table_pos, RelPc32, -4); break;
            case RelocKind::FuncTable64:
                distance(r.func->text_pos, RelPc64, i64(r.at) - r.addend);
                break;  // (from the table's start)
            default: no_relocation(r);
        }
    }
}
