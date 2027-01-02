#pragma once
// Calls as ARM64 has them (AAPCS64, and Apple's variant of it): where arguments and results are, and the code that puts
// them there.
#include "arch/a64/a64_asm.h"

namespace Ftl {
namespace {

// The register block, in 8-byte words: x0 to x7, v0 to v7 (two words each), x8, the stack arguments. Results are where
// the arguments were.
constexpr usize blk_gp = 0, blk_sse = 8, blk_rax = 0, blk_result = 24, blk_stack = 25, blk_x87 = 0, blk_x87_used = 26,
                blk_words = 32;
constexpr usize value_words = 8;            // the longest value in registers: four of 16 bytes
constexpr bool result_address_back = false;  // a result in memory: only the caller knows its address
constexpr bool narrow_extended = Ftlx::apple;  // the upper bits of an argument of less than 32 bits: others, anything
constexpr usize va_words = 5;                // what va_next needs to put an argument together
// Passed in another way than ftlc does: the address of a result goes into x8, a long double has 128 bits.
bool only_in_block(const Type* t, bool result) {
    return (result && t->is_aggregate()) || (t->is_float() && t->size == 16);
}

// Up to four numbers of one floating-point type, or vectors of one size, and nothing else: their size, or 0.
// n: how many (5: too many).
u32 same_floats(const Type* t, u32& n) {
    u32 size = 0;
    auto add = [&](u32 s, u32 count) {
        if (!s || !count || (size && s != size)) return false;
        return size = s, n = min(n + count, 5u), true;
    };
    if (t->kind == TypeKind::Array) {
        u32 one = 0;
        const u32 s = t->count > 0 ? same_floats(t->base, one) : 0;
        return add(s, u32(min<i64>(t->count, 5)) * one) ? size : 0;
    }
    if (!t->is_struct()) return t->is_float() && add(t->size, 1) ? size : 0;
    const StructDef* sd = t->sd;
    if (!sd) return 0;
    const StringView first = sd->fields.empty() ? StringView() : interner().name(sd->fields[0].name);
    if (first.starts_with("__ftl_v") || interner().name(sd->name) == "__ftl_f128")
        return (t->size == 8 || t->size == 16) && add(t->size, 1) ? size : 0;
    for (const BaseSpec& b : sd->bases) {
        if (!b.ty || b.is_virtual) return 0;
        if (b.ty->sd->fields.empty() && b.ty->sd->bases.empty()) continue;  // (an empty one counts only by the size)
        u32 k = 0;
        if (const u32 s = same_floats(b.ty, k); !add(s, k)) return 0;
    }
    u32 most = 0;
    const u32 before = n;
    for (const Field& f : sd->fields) {
        if (!f.ty || !f.ty->size) continue;
        u32 k = 0;
        const u32 s = f.bit_width ? 0 : same_floats(f.ty, k);
        if (sd->is_union || f.in_union) {
            if (!s || (size && s != size)) return 0;
            size = s, most = max(most, k);
        } else if (!add(s, k)) {
            return 0;
        }
    }
    if (most) n = sd->is_union ? before + most : n + most;
    return size;
}

// The alignment of a type's members, without one the class itself was given.
u32 members_align(const Type* t) {
    if (t->kind == TypeKind::Array) return members_align(t->base);
    if (!t->is_struct() || !t->sd || (t->sd->fields.empty() && t->sd->bases.empty())) return t->align;
    u32 a = 1;
    for (const BaseSpec& b : t->sd->bases)
        if (b.ty) a = max(a, b.ty->align);
    for (const Field& f : t->sd->fields)
        if (f.ty && !f.bit_width) a = max({a, f.align, f.ty->align});
    return a;
}

PluginParser::ArgPlace PluginParser::classify_arg(Type* t) {
    ArgPlace p;
    p.t = t;
    if (t->kind == TypeKind::Void) return p;
    if (t->kind == TypeKind::Ref) {
        p.kind = PassKind::Int;
        if (!passed_by_value(t)) return p;
        t = p.t = t->base;
    }
    auto words = [&](usize n) {
        p.kind = n ? PassKind::Regs : PassKind::None;
        for (usize w = 0; w < n; ++w) p.pieces.push_back({0, u8(8 * w), long_type});
    };
    if (Ftlx::two_words(t)) return words(2), p;
    if (!t->is_aggregate()) {
        p.kind = t->is_float() ? PassKind::Float : PassKind::Int;
        p.quad = t->is_float() && t->size == 16;
        return p;
    }
    p.kind = PassKind::Memory;
    if (!plain_copy(t)) return p;
    if (Ftlx::apple && t->empty_class()) return p.kind = PassKind::None, p;
    u32 n = 0;
    if (const u32 size = same_floats(t, n); size && n <= 4 && n * size == t->size) {
        p.kind = PassKind::Regs, p.floats = u8(n);
        for (u32 k = 0; k < n; ++k)
            if (size == 16)
                for (u32 w = 0; w < 2; ++w) p.pieces.push_back({u8(2 * k + w), u8(16 * k + 8 * w), long_type});
            else p.pieces.push_back({u8(2 * k), u8(size * k), size == 4 ? float_type : long_type});
        return p;
    }
    if (t->size <= 16) words((t->size + 7) / 8);
    return p;
}

// Where each argument is. On the stack AAPCS64 gives each at least 8 bytes. Apple's variant packs them there, lets a pair
// of registers begin at an odd number, and has everything behind the '...' on the stack, in steps of 8 bytes.
PluginParser::CallLayout PluginParser::call_layout(const Vec<Type*>& args, Type* ret, usize named) {
    CallLayout l;
    l.ret = classify_arg(ret);
    for (Piece& c : l.ret.pieces) c.reg = u8(l.ret.floats ? blk_sse + c.reg : c.at / 8);
    usize gp = 0, sse = 0;
    u32 bytes = 0;
    for (usize i = 0; i < args.size(); ++i) {
        ArgPlace p = classify_arg(args[i]);
        const bool dots = Ftlx::apple && i >= named;
        if (p.kind == PassKind::Memory) p.kind = PassKind::Int, p.by_address = true;
        const bool fp = p.kind == PassKind::Float || p.floats;
        const bool pairs = p.quad || (!p.by_address && p.kind == PassKind::Regs && members_align(p.t) >= 16);
        usize& used = fp ? sse : gp;
        const usize regs = p.floats ? p.floats : p.kind == PassKind::Regs ? p.pieces.size() : 1;
        if (p.kind == PassKind::None) {
            l.args.push_back(p);
            continue;
        }
        if (!fp && pairs && !Ftlx::apple) used += used & 1;
        if (dots || used + regs > 8) {
            if (!dots) used = 8;
            p.on_stack = true;
            u32 size = p.kind == PassKind::Regs ? (p.t->size + 7) / 8 * 8 : p.quad ? 16 : 8, align = pairs ? 16 : 8;
            if (Ftlx::apple && !dots && !p.by_address) {
                if (p.floats) size = p.t->size, align = size / p.floats;
                else if (p.kind != PassKind::Regs && p.t->kind != TypeKind::Ref) size = align = p.t->size;
                p.packed = size < 8;
            }
            p.at = bytes = (bytes + align - 1) / align * align;
            bytes += size;
        } else {
            p.reg[0] = u8(fp ? blk_sse + 2 * used : blk_gp + used);
            for (Piece& c : p.pieces) c.reg = u8(p.reg[0] + (fp ? c.reg : c.at / 8));
            used += regs;
        }
        l.args.push_back(p);
    }
    l.sse_used = sse, l.gp_used = gp, l.stack_words = (bytes + 7) / 8;
    return l;
}
// Whether the stack has an argument where FTLC's own functions don't look for it.
bool PluginParser::packs_stack(const Type* fty, usize from) {
    if (!Ftlx::apple || fty->params.size() - from <= 8) return false;
    const CallLayout l = call_layout({fty->params.begin() + from, fty->params.end()}, void_type);
    return any_of(l.args, [](const ArgPlace& p) { return p.packed; });
}

Func* PluginParser::naked(StringView name, Type* ret, ListRef<Type*> ps, const Vec<u32>& code, bool nothrow) {
    Func*& f = ext().fns_[String(name)];
    if (f) return f;
    f = internal_func(interner().intern(name), ret, ps);
    lx_.strings.emplace_back(reinterpret_cast<const char*>(code.data()), code.size() * 4);
    f->body = asm_defined_body(f, lx_.strings.size() - 1);
    if (!nothrow) ext().naked_.push_back(f);
    return f;
}

namespace Arm {  // the machine code
using namespace A64;
enum : u32 { Post = 1, At, Pre };  // (how ldstp changes the address)
u32 load_x(u32 a, u32 b, u32 from, i32 off, u32 how = At) { return ldstp(true, false, how, a, b, from, off); }
u32 store_x(u32 a, u32 b, u32 to, i32 off, u32 how = At) { return ldstp(false, false, how, a, b, to, off); }
u32 load_q(u32 a, u32 from, i32 off) { return ldstp_q(true, At, a, a + 1, from, off); }
u32 store_q(u32 a, u32 to, i32 off) { return ldstp_q(false, At, a, a + 1, to, off); }
u32 load_one(u32 a, u32 from, u32 off) { return ldst_uimm(3, 1, false, a, from, off); }
u32 store_one(u32 a, u32 to, u32 off) { return ldst_uimm(3, 0, false, a, to, off); }
u32 call(u32 reg) { return br(reg) | 1u << 21; }
constexpr u32 call_of = 0x94000000;  // (a function, which the link fills in)
constexpr u32 floats = 8 * blk_sse;

// A frame: x29, x30, x19 and a word that is free (library_exceptions/frames_arm64.cpp says this to the unwinder).
constexpr u32 frame = 32;
Vec<u32> enter() { return {store_x(FP, LR, SP, -i32(frame), Pre), mov_sp(FP, SP), store_one(19, SP, 16)}; }
Vec<u32> leave() { return {mov_sp(SP, FP), load_one(19, SP, 16), load_x(FP, LR, SP, frame, Post), ret()}; }
Vec<u32> joined(Vec<u32> a, const Vec<u32>& b) { return a.insert(a.end(), b.begin(), b.end()), a; }

// x0: the target, x1: the block, x2: the stack arguments, x3: their bytes.
Vec<u32> call_with_block() {
    return joined(joined(enter(), {mov_reg(1, 19, 1), mov_reg(1, 16, 0), add_ext(true, SP, SP, 3, 3, 0),
        subs_imm(1, 3, 3, 16), b_cond(MI, 16), ldst_reg(4, 1, true, 16, 2, 3), ldst_reg(4, 0, true, 16, SP, 3), b(-16),
        load_q(0, 19, floats), load_q(2, 19, floats + 32), load_q(4, 19, floats + 64), load_q(6, 19, floats + 96),
        load_one(8, 19, 8 * blk_result),
        load_x(2, 3, 19, 16), load_x(4, 5, 19, 32), load_x(6, 7, 19, 48), load_x(0, 1, 19, 0),
        call(16),
        store_x(0, 1, 19, 0), store_q(0, 19, floats), store_q(2, 19, floats + 32)}), leave());
}

// x16: a function that gets the block.
Vec<u32> enter_with_block() {
    return joined(enter(), {sub_imm(1, SP, SP, 8 * blk_words),
        store_x(0, 1, SP, 0), store_x(2, 3, SP, 16), store_x(4, 5, SP, 32), store_x(6, 7, SP, 48),
        store_q(0, SP, floats), store_q(2, SP, floats + 32), store_q(4, SP, floats + 64), store_q(6, SP, floats + 96),
        add_imm(1, 9, FP, frame), store_x(8, 9, SP, 8 * blk_result), mov_sp(0, SP), call(16)});
}
Vec<u32> leave_with_block() {
    return joined({load_x(0, 1, SP, 0), load_q(0, SP, floats), load_q(2, SP, floats + 32)}, leave());
}

// Calls a function and keeps what it changes, except x0 and x30. at: where the call is. descriptor: x0 is that of a
// thread-local (rt/dl.c), whose second word is the argument.
Vec<u32> keeping_registers(bool descriptor, u32& at) {
    constexpr u32 q = 160, size = q + 32 * 16;
    Vec<u32> save, load;
    for (u32 r = 1; r < 19; r += 2)
        save.push_back(store_x(r, r + 1, SP, i32(8 * r + 8))), load.push_back(load_x(r, r + 1, SP, i32(8 * r + 8)));
    for (u32 r = 0; r < 32; r += 2)
        save.push_back(store_q(r, SP, i32(q + 16 * r))), load.push_back(load_q(r, SP, i32(q + 16 * r)));
    Vec<u32> code{sub_imm(1, SP, SP, size), store_x(FP, LR, SP, 0), mov_sp(FP, SP)};
    code.insert(code.end(), save.begin(), save.end());
    if (descriptor) code.push_back(load_one(0, 0, 8));
    at = u32(code.size() * 4);
    code.push_back(call_of);
    code.insert(code.end(), load.begin(), load.end());
    for (u32 w : {load_x(FP, LR, SP, 0), add_imm(1, SP, SP, size), ret()}) code.push_back(w);
    return code;
}

Vec<u32> jump(u32 reg) { return {br(reg)}; }
Vec<u32> jump_to_stack_argument(u32 k) { return {load_one(16, SP, 8 * k), br(16)}; }
}

// void __ftlx_icall(long target, long* block, long* stack, long stack_bytes, long unused)
Func* PluginParser::indirect_call() {
    Vec<Type*> ps{long_type, ptr(long_type), ptr(long_type), long_type, long_type};
    if (has_frames()) return gnu_icall(Arm::call_with_block(), ps);
    return naked("__ftlx_icall", void_type, ps, Arm::call_with_block());
}

// Entered by a jump from entry_stub's stub with the address of its C half in x16.
Func* PluginParser::entry_common() { 
    return naked("__ftlx_entry", void_type, {}, Arm::joined(Arm::enter_with_block(), Arm::leave_with_block()));
}

// mov x29,#0; mov x30,#0; mov x1,x0; mov x0,sp; bl __ftlx_begin; brk #0
const String start_code = [] {
    const u32 code[] = {A64::movz(1, 29, 0), A64::movz(1, 30, 0), A64::mov_reg(1, 1, 0), A64::mov_sp(0, A64::SP),
        Arm::call_of, A64::brk0()};
    return String(reinterpret_cast<const char*>(code), sizeof code);
}();
constexpr u32 start_call = 16;

// The body of rt/dl.c's function for descriptors of thread-locals.
void PluginParser::tls_descriptor() {
    Func* f = rt_func("__ftl_x_tls_descriptor");
    u32 call_at = 0;
    const Vec<u32> code = Arm::keeping_registers(true, call_at);
    lx_.strings.emplace_back(reinterpret_cast<const char*>(code.data()), code.size() * 4);
    const usize at = lx_.strings.size() - 1;
    prog_.asm_refs[i64(at)] = {{rt_func("__ftl_x_tls_distance"), nullptr, 0, call_at, 'j'}};
    f->lazy = nullptr, f->body = asm_defined_body(f, at);
    ext().kept_.push_back(f);
}

// A function without arguments that calls f and changes no other registers than x0: clang's code relies on that where it
// asks for the address of a thread_local.
Func* PluginParser::keeping_registers(Func* f) {
    u32 call_at = 0;
    const Vec<u32> code = Arm::keeping_registers(false, call_at);
    Func* out = naked("__ftlx_keeping<" + String(interner().name(f->name)) + ">", f->ty->base, {}, code, true);
    prog_.asm_refs[i64(lx_.strings.size() - 1)] = {{f, nullptr, 0, call_at, 'j'}};
    return out;
}

// The code of entry_stub's stub, and where it names `half` and `common`. (Its last word is never run: adr gives its
// address, a jump to the C half.)
usize PluginParser::stub_code(Func* half, bool throws) {
    const u32 code[] = {A64::adr(16, 8), A64::b(0), A64::b(0)};
    lx_.strings.emplace_back(reinterpret_cast<const char*>(code), sizeof code);
    const usize at = lx_.strings.size() - 1;
    prog_.asm_refs[i64(at)] = {
        {throws ? gnu_entry_common() : entry_common(), nullptr, 0, 4, 'j'}, {half, nullptr, 0, 8, 'j'}};
    return at;
}

// What va_next (rt/va.c) has to know of an argument. c0: 1 general registers, 2 floating-point ones, c1: how many of
// these, and the size of each number.
PluginParser::VaPlace PluginParser::va_place(Type* t) {
    ArgPlace p = classify_arg(t);
    VaPlace v;
    const bool fp = p.kind == PassKind::Float || p.floats;
    v.none = p.kind == PassKind::None;
    v.c0 = v.none ? 0 : fp ? 2 : 1;
    if (fp) v.c1 = p.floats ? p.floats | int(t->size / p.floats) << 8 : 1 | int(t->size) << 8;
    v.flags = (p.quad || (p.kind == PassKind::Regs && members_align(t) >= 16) ? 2 : 0) | (p.quad ? 4 : 0)
        | (p.kind == PassKind::Memory ? 8 : 0);
    return v;
}

// A jump to its last argument. shape: one letter per argument before it (i word, d double, f float), '.', the result.
Func* PluginParser::jump_to_address(const String& shape) {
    auto type_of = [](char c) {
        return c == 'd' ? double_type : c == 'f' ? float_type : c == 'v' ? void_type : long_type;
    };
    Vec<Type*> ps;
    u32 ints = 0, sses = 0, stack = 0;
    for (char c : StringView(shape).substr(0, shape.find('.'))) {
        ps.push_back(type_of(c));
        u32& n = c == 'i' ? ints : sses;
        stack += n++ >= 8;
    }
    ps.push_back(long_type);
    if (!ext().quiet_ && has_frames()) return gnu_jump(shape, type_of(shape.back()), ps, stack, ints);
    const String name = (ext().quiet_ ? "__ftlx_jump_nx<" : "__ftlx_jump<") + shape + ">";
    return naked(name, type_of(shape.back()), ps, ints < 8 ? Arm::jump(ints) : Arm::jump_to_stack_argument(stack),
        ext().quiet_);
}

}
}
