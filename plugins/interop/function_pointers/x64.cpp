#pragma once
// Calls as x86-64 Linux has them (SysV): where arguments and results are, and the code that puts them there.

namespace Ftl {
namespace IR {
u32 sysv_classes(const Type* t);
}
namespace {

// The register block, in 8-byte words.
constexpr usize blk_gp = 0, blk_sse = 6, blk_rax = 22, blk_rdx = 23, blk_stack = 24,
                blk_x87 = 26,  // (two results: long double _Complex)
    blk_x87_used = 30, blk_words = 32, blk_result = 0;
constexpr usize value_words = 2;            // the longest value in registers
constexpr bool result_address_back = true;  // a result in memory: its address is returned
constexpr bool narrow_extended = !Ftlx::windows;  // callers extend arguments of less than 32 bits
constexpr usize va_words = 3;               // what va_next needs to put an argument together
constexpr bool only_in_block(const Type*, bool) { return false; }  // passed in another way than ftlc does

#include "interop/function_pointers/windows.cpp"

PluginParser::ArgPlace PluginParser::classify_arg(Type* t) {
    if (Ftlx::windows) return windows_arg(t);
    ArgPlace p;
    p.t = t;
    if (t->kind == TypeKind::Void) return p;
    if (t->kind == TypeKind::Ref) {
        p.kind = PassKind::Int;
        if (!passed_by_value(t)) return p;
        t = p.t = t->base;
    }
    if (Ftlx::two_words(t)) return p.kind = PassKind::Regs, p.cls[0] = p.cls[1] = Ftlx::ClsInteger, p;
    if (!t->is_aggregate()) {
        p.kind = t->is_float() ? PassKind::Float : PassKind::Int;
        return p;
    }
    p.kind = PassKind::Memory;
    if (is_cplx(t) && is_ld(cplx_part(t))) return p.x87 = 2, p;  // (as a result in st0 and st1)
    if (!plain_copy(t) || t->size > 16) return p;
    u32 c = IR::sysv_classes(t);
    p.cls[0] = u8(c & 15), p.cls[1] = u8(c >> 4);
    if (p.cls[0] == Ftlx::ClsMemory || p.cls[1] == Ftlx::ClsMemory) return p;
    if (p.cls[0] == Ftlx::ClsX87) return p.x87 = 1, p;
    p.kind = p.cls[0] || p.cls[1] ? PassKind::Regs : PassKind::None;
    return p;
}

// Where SysV puts each argument.
PluginParser::CallLayout PluginParser::call_layout(const Vec<Type*>& args, Type* ret, usize) {
    if (Ftlx::windows) return windows_layout(args, ret);
    auto fill_pieces = [&](ArgPlace& p) {
        for (usize w = 0; w < 2; ++w)
            if (p.kind == PassKind::Regs && p.cls[w]) p.pieces.push_back({p.reg[w], u8(8 * w), long_type});
    };
    CallLayout l;
    l.ret = classify_arg(ret);
    usize gp = l.ret.kind == PassKind::Memory && !l.ret.x87, sse = 0;
    for (Type* t : args) {
        ArgPlace p = classify_arg(t);
        usize words = 1, ints = p.kind == PassKind::Int, sses = p.kind == PassKind::Float;
        if (p.kind == PassKind::Regs)
            for (u8 c : p.cls) ints += c == Ftlx::ClsInteger, sses += c == Ftlx::ClsSse;
        if (p.kind == PassKind::Regs || p.kind == PassKind::Memory) words = (p.t->size + 7) / 8;
        if (p.kind == PassKind::None) {
        } else if (p.kind == PassKind::Memory || gp + ints > 6 || sse + sses > 8) {
            p.on_stack = true;
            if (p.t->is_aggregate() && p.t->align > 8) l.stack_words += l.stack_words & 1;
            p.at = u32(8 * l.stack_words);
            l.stack_words += words;
        } else if (p.kind == PassKind::Int) {
            p.reg[0] = u8(blk_gp + gp++);
        } else if (p.kind == PassKind::Float) {
            p.reg[0] = u8(blk_sse + 2 * sse++);
        } else {
            for (usize w = 0; w < 2; ++w)
                p.reg[w] = u8(p.cls[w] == Ftlx::ClsInteger ? blk_gp + gp++
                              : p.cls[w] == Ftlx::ClsSse   ? blk_sse + 2 * sse++
                              : p.cls[w] == Ftlx::ClsSseUp ? blk_sse + 2 * (sse - 1) + 1
                                                           : 0);
        }
        fill_pieces(p);
        l.args.push_back(p);
    }
    l.sse_used = sse, l.gp_used = gp;
    if (l.ret.kind == PassKind::Regs) {
        usize ints = 0, sses = 0;
        for (usize w = 0; w < 2; ++w)
            l.ret.reg[w] = u8(l.ret.cls[w] == Ftlx::ClsInteger ? blk_rax + ints++
                              : l.ret.cls[w] == Ftlx::ClsSse   ? blk_sse + 2 * sses++
                              : l.ret.cls[w] == Ftlx::ClsSseUp ? blk_sse + 2 * (sses - 1) + 1
                                                               : 0);
        fill_pieces(l.ret);
    }
    return l;
}

usize PluginParser::assemble_text(StringView text) {
    String out;
    if (String err = assemble_att(text, out); !err.empty()) fatal(SrcLoc{}, "internal: ftlx asm: {}", err);
    lx_.strings.push_back(std::move(out));
    return lx_.strings.size() - 1;
}

Func* PluginParser::naked(StringView name, Type* ret, ListRef<Type*> ps, StringView text, bool nothrow) {
    Func*& f = ext().fns_[String(name)];
    if (f) return f;
    f = internal_func(interner().intern(name), ret, ps);
    f->body = asm_defined_body(f, assemble_text(text));
    if (!nothrow) ext().naked_.push_back(f);
    return f;
}

// void __ftlx_icall(long target, long* block, long* stack, long stack_bytes, long rax)
Func* PluginParser::indirect_call() {
    static constexpr const char* text = R"(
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
    2:  movups 48(%rbx), %xmm0
        movups 64(%rbx), %xmm1
        movups 80(%rbx), %xmm2
        movups 96(%rbx), %xmm3
        movups 112(%rbx), %xmm4
        movups 128(%rbx), %xmm5
        movups 144(%rbx), %xmm6
        movups 160(%rbx), %xmm7
        movq (%rbx), %rdi
        movq 8(%rbx), %rsi
        movq 16(%rbx), %rdx
        movq 24(%rbx), %rcx
        movq 32(%rbx), %r8
        movq 40(%rbx), %r9
        call *%r11
        movq %rax, 176(%rbx)
        movq %rdx, 184(%rbx)
        movups %xmm0, 48(%rbx)
        movups %xmm1, 64(%rbx)
        cmpq $0, 240(%rbx)
        je 3f
        fstpt 208(%rbx)
        cmpq $1, 240(%rbx)
        je 3f
        fstpt 224(%rbx)
    3:  leaq -16(%rbp), %rsp
        popq %r12
        popq %rbx
        popq %rbp
        ret
)";
    Vec<Type*> ps{long_type, ptr(long_type), ptr(long_type), long_type, long_type};
    if (Ftlx::windows) return naked("__ftlx_icall", void_type, ps, windows_call);
    if (has_frames()) return gnu_icall(text, ps);
    return naked("__ftlx_icall", void_type, ps, text);
}

// Entered by a jump from entry_stub's stub with the address of its C half in r11.
static constexpr const char* entry_in = R"(
        pushq %rbp
        movq %rsp, %rbp
        subq $256, %rsp
        movq %rdi, (%rsp)
        movq %rsi, 8(%rsp)
        movq %rdx, 16(%rsp)
        movq %rcx, 24(%rsp)
        movq %r8, 32(%rsp)
        movq %r9, 40(%rsp)
        movups %xmm0, 48(%rsp)
        movups %xmm1, 64(%rsp)
        movups %xmm2, 80(%rsp)
        movups %xmm3, 96(%rsp)
        movups %xmm4, 112(%rsp)
        movups %xmm5, 128(%rsp)
        movups %xmm6, 144(%rsp)
        movups %xmm7, 160(%rsp)
        leaq 16(%rbp), %r10
        movq %r10, 192(%rsp)
        movq $0, 240(%rsp)
        movq %rsp, %rdi
        call *%r11
)";
static constexpr const char* entry_out = R"(
        movq 176(%rsp), %rax
        movq 184(%rsp), %rdx
        movups 48(%rsp), %xmm0
        movups 64(%rsp), %xmm1
        cmpq $1, 240(%rsp)
        jb 1f
        je 2f
        fldt 224(%rsp)
    2:  fldt 208(%rsp)
    1:  leave
        ret
)";
// xor %ebp,%ebp; mov %rsp,%rdi; mov %rdx,%rsi; and $-16,%rsp; call __ftlx_begin; hlt
constexpr StringView start_code{"\x31\xED\x48\x89\xE7\x48\x89\xD6\x48\x83\xE4\xF0\xE8\0\0\0\0\xF4", 18};
constexpr u32 start_call = 13;

void PluginParser::tls_descriptor() {}  // (not used by gcc here)
Func* PluginParser::keeping_registers(Func* f) { return f; }  // (only macOS needs it)
bool PluginParser::packs_stack(const Type*, usize) { return false; }  // (every argument there has 8 bytes)

Func* PluginParser::entry_common() {
    return naked("__ftlx_entry", void_type, {}, Ftlx::windows ? String(windows_entry) : String(entry_in) + entry_out);
}

// The code of entry_stub's stub: lea half(%rip), %r11; jmp common
usize PluginParser::stub_code(Func* half, bool throws) {
    lx_.strings.emplace_back("\x4C\x8D\x1D\0\0\0\0\xE9\0\0\0\0", 12);
    const usize at = lx_.strings.size() - 1;
    prog_.asm_refs[i64(at)] = {
        {half, nullptr, 0, 3, 'j'}, {throws ? gnu_entry_common() : entry_common(), nullptr, 0, 8, 'j'}};
    return at;
}

// What va_next (rt/va.c) has to know of an argument: the classes of its two words, its size, whether its address is
// a multiple of 16.
PluginParser::VaPlace PluginParser::va_place(Type* t) {
    ArgPlace p = classify_arg(t);
    VaPlace v;
    if (Ftlx::windows) return v.flags = p.by_address ? 8 : 0, v;
    if (p.kind == PassKind::Int) v.c0 = 1;
    else if (p.kind == PassKind::Float) v.c0 = 2;
    else if (p.kind == PassKind::Regs)
        for (usize w = 0; w < 2; ++w)
            (w ? v.c1 : v.c0) = p.cls[w] == Ftlx::ClsInteger ? 1
                : p.cls[w] == Ftlx::ClsSse                   ? 2
                : p.cls[w] == Ftlx::ClsSseUp                 ? 3
                                                             : 0;
    v.none = p.kind == PassKind::None;
    v.flags = t->align > 8 || p.x87 ? 2 : 0;
    return v;
}

// A jump to its last argument. shape: one letter per argument before it (i word, d double, f float), '.', the result.
Func* PluginParser::jump_to_address(const String& shape) {
    static constexpr const char* regs[] = {"rdi", "rsi", "rdx", "rcx", "r8", "r9"};
    auto type_of = [](char c) {
        return c == 'd' ? double_type : c == 'f' ? float_type : c == 'v' ? void_type : long_type;
    };
    Vec<Type*> ps;
    usize ints = 0, sses = 0, stack = 0;
    for (char c : StringView(shape).substr(0, shape.find('.'))) {
        ps.push_back(type_of(c));
        usize& n = c == 'i' ? ints : sses;
        stack += n >= (c == 'i' ? 6u : 8u);
        ++n;
    }
    ps.push_back(long_type);
    if (!ext().quiet_ && has_frames())
        return gnu_jump(shape, type_of(shape.back()), ps, stack, ints < 6 ? regs[ints] : nullptr);
    String text = ints < 6 ? "jmp *%" + String(regs[ints]) + "\n"
                           : "movq " + std::to_string(8 + 8 * stack) + "(%rsp), %r11\njmp *%r11\n";
    Func* f = naked((ext().quiet_ ? "__ftlx_jump_nx<" : "__ftlx_jump<") + shape + ">", type_of(shape.back()), ps, text,
        ext().quiet_);
    return f;
}

}
}
