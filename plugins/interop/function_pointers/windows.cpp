// Calls as Windows x64 has them. The n-th argument is in the n-th of rcx, rdx, r8, r9 or xmm0 to xmm3, the others on the
// stack behind 32 bytes that belong to the called function. What doesn't have 1, 2, 4 or 8 bytes is passed by address.
// A member function returns every struct by an address, which comes after 'this'. That is done for virtual ones, through
// the class's table: FTLC's own files have no other calls of them from outside.

PluginParser::ArgPlace PluginParser::windows_arg(Type* t) {
    ArgPlace p;
    p.t = t;
    if (t->kind == TypeKind::Void) return p;
    p.kind = PassKind::Int;
    if (t->kind == TypeKind::Ref) {
        if (!passed_by_value(t)) return p;
        t = p.t = t->base;
    }
    if (!t->is_aggregate()) {
        if (t->size > 8) fatal(SrcLoc{}, "a {} isn't passed between files on Windows", t->is_float() ? "long double" : "__int128");
        if (t->is_float()) p.kind = PassKind::Float;
        return p;
    }
    if (!t->size) return p.kind = PassKind::None, p;
    if (t->size > 8 || t->size & (t->size - 1) || !plain_copy(t)) return p.by_address = true, p;
    p.kind = PassKind::Regs;
    return p;
}

PluginParser::CallLayout PluginParser::windows_layout(const Vec<Type*>& args, Type* ret) {
    CallLayout l;
    l.ret = windows_arg(ret);
    if (l.ret.by_address) l.ret.kind = PassKind::Memory;
    if (l.ret.kind == PassKind::Regs) l.ret.pieces.push_back({u8(blk_rax), 0, long_type});
    if (this_first_ && ret->is_aggregate()) l.ret.kind = PassKind::Memory, l.before_result = 1;
    usize n = l.ret.kind == PassKind::Memory && !l.before_result;
    for (Type* t : args) {
        ArgPlace p = windows_arg(t);
        if (p.kind == PassKind::Float && n < 4) l.sse_used |= usize{1} << n;  // (a bit for each: windows_call)
        if (p.kind == PassKind::None) {
        } else if (n >= 4) {
            p.on_stack = true, p.at = u32(8 * l.stack_words++);
        } else {
            p.reg[0] = u8(p.kind == PassKind::Float ? blk_sse + 2 * n : blk_gp + n);
            if (p.kind == PassKind::Regs) p.pieces.push_back({p.reg[0], 0, long_type});
            ++n;
        }
        l.args.push_back(p);
        n += l.before_result && l.args.size() == 1;
    }
    l.gp_used = n;
    return l;
}

// As indirect_call's. rax: which arguments are floating-point ones; a variadic function looks for them in the general
// registers too.
static constexpr const char* windows_call = R"(
        pushq %rbp
        movq %rsp, %rbp
        pushq %rbx
        pushq %r12
        movq %rsi, %rbx
        movq %rdi, %r11
        movq %r8, %rax
        subq %rcx, %rsp
    1:  subq $8, %rcx
        js 2f
        movq (%rdx,%rcx), %r10
        movq %r10, (%rsp,%rcx)
        jmp 1b
    2:  subq $32, %rsp
        movups 48(%rbx), %xmm0
        movups 64(%rbx), %xmm1
        movups 80(%rbx), %xmm2
        movups 96(%rbx), %xmm3
        movq (%rbx), %rcx
        movq 8(%rbx), %rdx
        movq 16(%rbx), %r8
        movq 24(%rbx), %r9
        testl $1, %eax
        je 3f
        movq 48(%rbx), %rcx
    3:  testl $2, %eax
        je 4f
        movq 64(%rbx), %rdx
    4:  testl $4, %eax
        je 5f
        movq 80(%rbx), %r8
    5:  testl $8, %eax
        je 6f
        movq 96(%rbx), %r9
    6:  call *%r11
        movq %rax, 176(%rbx)
        movups %xmm0, 48(%rbx)
        leaq -16(%rbp), %rsp
        popq %r12
        popq %rbx
        popq %rbp
        ret
)";
// As entry_in and entry_out. Windows' callers expect rdi, rsi and xmm6 to xmm15 back. The registers' arguments go to the 32
// bytes before those on the stack, so that a variadic function finds all of them in a row.
static constexpr const char* windows_entry = R"(
        pushq %rbp
        movq %rsp, %rbp
        subq $432, %rsp
        movq %rcx, (%rsp)
        movq %rdx, 8(%rsp)
        movq %r8, 16(%rsp)
        movq %r9, 24(%rsp)
        movq %rcx, 16(%rbp)
        movq %rdx, 24(%rbp)
        movq %r8, 32(%rbp)
        movq %r9, 40(%rbp)
        movups %xmm0, 48(%rsp)
        movups %xmm1, 64(%rsp)
        movups %xmm2, 80(%rsp)
        movups %xmm3, 96(%rsp)
        movq %rdi, 256(%rsp)
        movq %rsi, 264(%rsp)
        movups %xmm6, 272(%rsp)
        movups %xmm7, 288(%rsp)
        movups %xmm8, 304(%rsp)
        movups %xmm9, 320(%rsp)
        movups %xmm10, 336(%rsp)
        movups %xmm11, 352(%rsp)
        movups %xmm12, 368(%rsp)
        movups %xmm13, 384(%rsp)
        movups %xmm14, 400(%rsp)
        movups %xmm15, 416(%rsp)
        leaq 48(%rbp), %r10
        movq %r10, 192(%rsp)
        movq %rsp, %rdi
        call *%r11
        movq 176(%rsp), %rax
        movups 48(%rsp), %xmm0
        movq 256(%rsp), %rdi
        movq 264(%rsp), %rsi
        movups 272(%rsp), %xmm6
        movups 288(%rsp), %xmm7
        movups 304(%rsp), %xmm8
        movups 320(%rsp), %xmm9
        movups 336(%rsp), %xmm10
        movups 352(%rsp), %xmm11
        movups 368(%rsp), %xmm12
        movups 384(%rsp), %xmm13
        movups 400(%rsp), %xmm14
        movups 416(%rsp), %xmm15
        leave
        ret
)";
