#pragma once
// Function pointers that are code addresses (-freal-function-pointers).
//
// A call through a pointer still goes through one dispatcher per signature, but its body jumps to the address:
//   plain signatures   direct_call: one shared "jmp *%reg" per register shape. ftlc passes these as SysV does.
//   the others         marshal_call: fills a register block and calls __ftlx_icall (structs by value, long
//                      double, __int128, variadic).
// The address of a function with such a signature is that of a stub (entry_stub) which does the reverse.

namespace Ftl {
namespace IR {
u32 sysv_classes(const Type* t);
}
namespace {

// The register block, in 8-byte words.
constexpr usize blk_gp = 0, blk_sse = 6, blk_rax = 22, blk_rdx = 23, blk_stack = 24,
                blk_x87 = 26,  // (two results: long double _Complex)
    blk_x87_used = 30, blk_words = 32;

// The runtime function of that name, for a call.
Func* PluginParser::rt_func(StringView name) {
    find_runtime(name);
    return rt(name);
}

// The type under which the calls through pointers look for f: a member function has its class in front, as a pointer to
// it has. (Without the class a call through a plain pointer with the same parameters would take f for one of its
// functions.)
usize PluginParser::fn_id(Func* f) {
    static_assert(first_func_id == Ftlx::first_fn);
    return usize(func_id(f, id_type(f)) - first_func_id);
}

Type* PluginParser::id_type(Func* f) {
    Type* t = visible_func_type(f);
    return f->cls && !f->is_static ? member_ptr_type(f->cls, t, f->const_method)->base : t;
}
Expr* PluginParser::fn_word(Func* f) {
    Type* t = visible_func_type(f);
    return cast(int_lit(func_id(f, t), ptr(t), SrcLoc{}), long_type);
}

// Whether a class is copied like C's when it is an argument or a result. With -fabi=gnu its assignments don't count
// (std::pair has some): it must have a copy or move constructor that isn't deleted, and those and the destructor must
// be trivial.
bool PluginParser::plain_copy(Type* t) {
    if (!Ftlx::itanium || !t->is_struct() || !t->sd->complete)
        return trivially_copyable(t);  // (which doesn't look at the destructor)
    signed char& known = ext().plain_copies_[t->sd];
    if (known) return known > 0;
    auto is = [&](const char* trait) { return trait_value(trait, {t}); };
    bool via = false;
    const bool copy = is("is_trivially_copy_constructible"), move = is("is_trivially_move_constructible");
    const bool no_copy = deleted_copy_in(t, true, &via), no_move = t->sd->sm.del(SmMoveCtor);
    const bool r = !t->sd->polymorphic && t->sd->vbases.empty() && (copy || no_copy) && (move || no_move)
        && (copy || move) && is("is_trivially_destructible");
    ext().plain_copies_[t->sd] = r ? 1 : -1;
    return r;
}
// A class ftlc passes by address although SysV passes its value.
bool PluginParser::passed_by_value(const Type* p) {
    return p->kind == TypeKind::Ref && p->copy_in && plain_copy(p->base);
}

bool PluginParser::needs_marshalling(const Type* fty, usize from) {
    if (fty->variadic || (fty->base->is_aggregate() && plain_copy(fty->base)) || Ftlx::two_words(fty->base)
        || Ftlx::data_member(fty->base))
        return true;
    for (usize i = from; i < fty->params.size(); ++i)
        if (passed_by_value(fty->params[i]) || Ftlx::two_words(fty->params[i]) || Ftlx::data_member(fty->params[i]))
            return true;
    return false;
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
PluginParser::CallLayout PluginParser::call_layout(const Vec<Type*>& args, Type* ret) {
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
            p.at = u32(l.stack_words);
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
Func* PluginParser::entry_common() { return naked("__ftlx_entry", void_type, {}, String(entry_in) + entry_out); }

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

Expr* PluginParser::word_of(Var* a, usize k, Type* t) {
    SrcLoc loc{};
    Expr* at = addr_of(index(var_ref(a, loc), int_lit(i64(k), long_type, loc), loc));
    return pun(un(ExprKind::Deref, t, cast(at, ptr(t))));
}

Expr* PluginParser::copy_value(Expr* to, Expr* from, Type* t) {
    return cast(bin(ExprKind::Assign, t, to, from), void_type);
}

// d's body: d's parameters [first, end) go where SysV wants them; the target's address is d's parameter fp_id, or
// target.
void PluginParser::marshal_call(Func* d, Type* fty, usize first, usize end, Expr* target) {
    SrcLoc loc{};
    Override in_d(fn_, d);
    Override keep_ret(ret_slot_, static_cast<Var*>(nullptr));
    d->locals.resize(d->params.size());
    Type* rt = fty->base;
    Vec<Type*> types;
    for (usize i = first; i < end; ++i) types.push_back(d->params[i]->ty);
    CallLayout l = call_layout(types, rt);
    Stmt* body = mk_stmt(StmtKind::Block, loc);
    auto emit = [&](Expr* e) { body->list().push_back(expr_stmt(e, loc)); };
    Var* b = new_temp(array(long_type, i64(blk_words)), loc);
    Var* st = new_temp(array(long_type, i64(l.stack_words + 2)), loc);
    auto pointee = [&](Var* p, Type* t) {
        return Ftlx::two_words(t) ? var_ref(p, loc) : un(ExprKind::Deref, t, var_node(p, ptr(t), loc));
    };
    auto word = [&](Var* p) {
        return p->ty->kind == TypeKind::Ref ? cast(var_node(p, ptr(p->ty->base), loc), long_type)
                                            : cast(var_ref(p, loc), long_type);
    };
    if (l.ret.kind == PassKind::Memory && !l.ret.x87) emit(assign(word_of(b, 0, long_type), word(d->params[0])));
    for (usize i = first; i < end; ++i) {
        Var* v = d->params[i];
        const ArgPlace& p = l.args[i - first];
        Var* to = p.on_stack ? st : b;
        usize at = p.on_stack ? p.at : p.reg[0];
        if (p.kind == PassKind::None) continue;
        if (Ftlx::data_member(v->ty)) emit(assign(word_of(to, at, Types::unqual(v->ty)), var_ref(v, loc)));
        else if (p.kind == PassKind::Int) emit(assign(word_of(to, at, long_type), word(v)));
        else if (p.kind == PassKind::Float) emit(assign(word_of(to, at, Types::unqual(v->ty)), var_ref(v, loc)));
        else if (p.on_stack) emit(copy_value(word_of(st, at, p.t), pointee(v, p.t), p.t));
        else {
            Var* t = new_temp(array(long_type, 2), loc);
            emit(copy_value(word_of(t, 0, p.t), pointee(v, p.t), p.t));
            for (usize w = 0; w < 2; ++w)
                if (p.cls[w]) emit(assign(word_of(b, p.reg[w], long_type), word_of(t, w, long_type)));
        }
    }
    Expr* rax = int_lit(i64(l.sse_used), long_type, loc);  // (al: SysV wants it for variadic functions)
    emit(assign(word_of(b, blk_x87_used, long_type), int_lit(l.ret.x87, long_type, loc)));
    auto address = [&](Var* a) { return addr_of(index(var_ref(a, loc), int_lit(0, long_type, loc), loc)); };
    Func* icall = indirect_call();
    Expr* c = mk(ExprKind::Call, void_type, loc);
    c->fn = icall;
    use(icall);
    for (Expr* a : {target ? target : word(d->params[d->fp_id]), address(b), address(st),
                    int_lit(i64((l.stack_words + 1) / 2 * 16), long_type, loc), rax})
        c->args().push_back(a);
    emit(c);
    Stmt* r = mk_stmt(StmtKind::Return, loc);
    if (rt->is_aggregate()) {
        Expr* out = pointee(d->params[0], rt);
        if (l.ret.x87) {
            emit(copy_value(out, word_of(b, blk_x87, rt), rt));
        } else if (l.ret.kind == PassKind::Regs) {
            Var* t = new_temp(array(long_type, 2), loc);
            for (usize w = 0; w < 2; ++w)
                if (l.ret.cls[w]) emit(assign(word_of(t, w, long_type), word_of(b, l.ret.reg[w], long_type)));
            emit(copy_value(out, word_of(t, 0, rt), rt));
        }
    } else if (Ftlx::two_words(rt)) {
        Var* t = new_temp(array(long_type, 2), loc);
        for (usize w = 0; w < 2; ++w) emit(assign(word_of(t, w, long_type), word_of(b, l.ret.reg[w], long_type)));
        r->expr = word_of(t, 0, Types::unqual(rt));
    } else if (rt->kind == TypeKind::Ref) {
        r->expr = word_of(b, blk_rax, ptr(rt->base));
    } else if (rt->kind != TypeKind::Void) {
        r->expr = word_of(b, rt->is_float() ? blk_sse : blk_rax, Types::unqual(rt));
    }
    body->list().push_back(r);
    d->body = body;
}

void PluginParser::direct_call(Func* d, Type* fty, usize first, usize end, Expr* target) {
    SrcLoc loc{};
    Override in_d(fn_, d);
    Override keep_ret(ret_slot_, static_cast<Var*>(nullptr));
    d->locals.resize(d->params.size());
    Type* rt = fty->base;
    String shape;
    Vec<Expr*> args;
    for (usize i = 0; i < end; ++i) {
        if (i >= first || i < d->hidden) {
            Var* p = d->params[i];
            bool real = p->ty->is_float();
            shape += !real ? 'i' : p->ty->kind == TypeKind::Float ? 'f' : 'd';
            args.push_back(real                            ? var_ref(p, loc)
                           : p->ty->kind == TypeKind::Ref ? cast(var_node(p, ptr(p->ty->base), loc), long_type)
                                                          : cast(var_ref(p, loc), long_type));
        }
    }
    bool none = rt->kind == TypeKind::Void || rt->is_aggregate();
    shape += '.';
    shape += none ? 'v' : !rt->is_float() ? 'i' : rt->kind == TypeKind::Float ? 'f' : 'd';
    Func* jump = jump_to_address(shape);
    Expr* c = mk(ExprKind::Call, jump->ty->base, loc);
    c->fn = jump;
    use(jump);
    for (Expr* a : args) c->args().push_back(a);
    c->args().push_back(target ? target : cast(var_ref(d->params[d->fp_id], loc), long_type));
    Stmt* r = mk_stmt(StmtKind::Return, loc);
    Stmt* body = mk_stmt(StmtKind::Block, loc);
    if (none) {
        body->list().push_back(expr_stmt(c, loc));
    } else if (rt->kind == TypeKind::Ref) {
        r->expr = cast(c, ptr(rt->base));
    } else {
        // C leaves the register's upper bits undefined: keep only the type's own.
        Type* own = rt->size == 1 ? uchar_type : rt->size == 2 ? ushort_type : nullptr;
        r->expr = cast(own && rt->is_integer() ? cast(c, own) : c, rt);
    }
    body->list().push_back(r);
    d->body = body;
}

// The function whose code address stands for f: a stub that jumps to __ftlx_entry with r11 = this C half.
Func* PluginParser::entry_stub(Func* f) {
    SrcLoc loc{};
    String n = std::to_string(ext().fns_.size()) + "." + String(interner().name(f->name));
    Func* half = internal_func(interner().intern("__ftlx_in." + n), void_type, {ptr(long_type)});
    {
        Override in_half(fn_, half);
        Override keep_ret(ret_slot_, static_cast<Var*>(nullptr));
        Type* rt = f->ty->base;
        bool sret = rt->is_aggregate();
        usize hidden = sret ? 1 : 0;
        Vec<Type*> types(f->ty->params.begin() + hidden, f->ty->params.end());
        CallLayout l = call_layout(types, rt);
        Stmt* body = mk_stmt(StmtKind::Block, loc);
        auto emit = [&](Expr* e) { body->list().push_back(expr_stmt(e, loc)); };
        Var* b = half->params[0];
        Expr* c = mk(ExprKind::Call, sret ? void_type : rt->kind == TypeKind::Ref ? ptr(rt->base) : rt, loc);
        c->fn = f;
        use(f);
        Var* result = nullptr;
        if (sret) {
            Type* to = f->ty->params[0];
            if (l.ret.kind == PassKind::Memory && !l.ret.x87) {
                c->args().push_back(word_of(b, 0, to));
            } else {
                result = new_temp(array(long_type, 2), loc);
                c->args().push_back(addr_of(word_of(result, 0, rt)));
            }
        }
        Var* st = new_temp(ptr(long_type), loc);
        emit(assign(var_ref(st, loc), word_of(b, blk_stack, ptr(long_type))));
        for (const ArgPlace& p : l.args) {
            Var* from = p.on_stack ? st : b;
            usize at = p.on_stack ? p.at : p.reg[0];
            if (p.kind == PassKind::Int && p.t->kind == TypeKind::Ref) {
                c->args().push_back(word_of(from, at, ptr(p.t->base)));
            } else if (p.kind == PassKind::Int || p.kind == PassKind::Float) {
                c->args().push_back(word_of(from, at, Types::unqual(p.t)));
            } else if (p.on_stack) {
                c->args().push_back(
                    Ftlx::two_words(p.t) ? word_of(st, at, Types::unqual(p.t)) : addr_of(word_of(st, at, p.t)));
            } else {
                Var* t = new_temp(array(long_type, 2), loc);
                for (usize w = 0; w < 2; ++w)
                    if (p.cls[w]) emit(assign(word_of(t, w, long_type), word_of(b, p.reg[w], long_type)));
                c->args().push_back(
                    Ftlx::two_words(p.t) ? word_of(t, 0, Types::unqual(p.t)) : addr_of(word_of(t, 0, p.t)));
            }
        }
        if (f->ty->variadic) {
            // Every caller follows SysV: a cursor over its registers and stack stands in for ftlc's slots.
            ext().cursors_ = true;
            auto lit = [&](usize v) { return int_lit(i64(v), long_type, loc); };
            c->args().push_back(call(rt_func("__ftl_x_va_begin"),
                {var_ref(b, loc), lit(l.gp_used), lit(l.sse_used), lit(l.stack_words)}, loc));
        }
        if (sret || rt->kind == TypeKind::Void) {
            emit(c);
        } else if (rt->is_float()) {
            emit(assign(word_of(b, blk_sse, Types::unqual(rt)), c));
        } else if (Ftlx::two_words(rt)) {
            Var* t = new_temp(array(long_type, 2), loc);
            emit(assign(word_of(t, 0, Types::unqual(rt)), c));
            for (usize w = 0; w < 2; ++w) emit(assign(word_of(b, l.ret.reg[w], long_type), word_of(t, w, long_type)));
        } else if (Ftlx::data_member(rt)) {
            emit(assign(word_of(b, blk_rax, Types::unqual(rt)), c));
        } else {
            emit(assign(word_of(b, blk_rax, long_type), cast(c, long_type)));
        }
        if (result && l.ret.x87) {
            emit(copy_value(word_of(b, blk_x87, rt), word_of(result, 0, rt), rt));
            emit(assign(word_of(b, blk_x87_used, long_type), int_lit(l.ret.x87, long_type, loc)));
        } else if (result) {
            for (usize w = 0; w < 2; ++w)
                if (l.ret.cls[w]) emit(assign(word_of(b, l.ret.reg[w], long_type), word_of(result, w, long_type)));
        } else if (sret) {
            emit(assign(word_of(b, blk_rax, long_type), word_of(b, 0, long_type)));
        }
        body->list().push_back(mk_stmt(StmtKind::Return, loc));
        half->body = body;
    }
    // lea half(%rip), %r11; jmp __ftlx_entry
    Func* stub = internal_func(interner().intern("__ftlx_at." + n), void_type, {});
    lx_.strings.emplace_back("\x4C\x8D\x1D\0\0\0\0\xE9\0\0\0\0", 12);
    usize code = lx_.strings.size() - 1;
    prog_.asm_refs[i64(code)] = {
        {half, nullptr, 0, 3, 'j'}, {lets_exceptions_out(f) ? gnu_entry_common() : entry_common(), nullptr, 0, 8, 'j'}};
    stub->body = asm_defined_body(stub, code);
    ext().fns_["entry " + n] = stub;
    return stub;
}

// A variadic call has its own dispatcher for the argument types of the call: SysV needs to know their classes.
Expr* PluginParser::call_variadic_address(Expr* fp, Type* fty, Vec<Expr*>& args, SrcLoc loc) {
    ThinVec<Type*> ps = fty->params;
    for (usize i = fty->params.size(); i < args.size(); ++i) {
        args[i] = promote_vararg(decay(args[i]));
        Type* t = Types::unqual(args[i]->ty);
        if (t->is_struct()) t = ref(t), t->copy_in = true;
        ps.push_back(t);
    }
    Type* sig = func(fty->base, std::move(ps), false);
    String key = "variadic " + std::to_string(fty->params.size()) + " " + sig_key(sig);
    Func*& d = ext().fns_[key];
    if (!d) {
        Vec<Type*> all;
        bool sret = fty->base->is_aggregate();
        if (sret) all.push_back(ptr(fty->base));
        for (Type* p : sig->params) all.push_back(p);
        all.push_back(long_type);
        d = internal_func(interner().intern("__ftlx_vcall." + std::to_string(ext().fns_.size())), fty->base, all);
        d->hidden = sret;
        if (all.size() > 250) fatal(loc, "too many arguments in a variadic call through a pointer");
        d->fp_id = u8(all.size() - 1);
        d->dispatcher = true;
        if (sret) d->params[0]->name = sym_ret_;
        ext().variadics_.push_back({d, sig});
    }
    return call_dispatcher(d, fp, args, loc);
}

// The pointer va_arg reads through: ftlc's slot, or what a cursor points at (rt/va.c).
Expr* PluginParser::va_next(Expr* ap, Type* t, i64 step, SrcLoc loc) {
    bool by_pointer = cxx() && t->is_class() && !(t->is_struct() && t->size <= 8);
    ArgPlace p = classify_arg(by_pointer && !plain_copy(t) ? long_type : t);
    int c[2] = {0, 0};
    if (p.kind == PassKind::Int) c[0] = 1;
    else if (p.kind == PassKind::Float) c[0] = 2;
    else if (p.kind == PassKind::Regs)
        for (usize w = 0; w < 2; ++w)
            c[w] = p.cls[w] == Ftlx::ClsInteger ? 1 : p.cls[w] == Ftlx::ClsSse ? 2 : p.cls[w] == Ftlx::ClsSseUp ? 3 : 0;
    const i64 size = p.kind == PassKind::None ? 0 : i64(t->size);  // (SysV passes nothing for an empty class)
    int flags = (by_pointer && plain_copy(t)) | (t->align > 8 || p.x87 ? 2 : 0);
    Var* tmp = new_temp(array(ptr(void_type), 3), loc);
    auto lit = [&](i64 v, Type* ty) { return int_lit(v, ty, loc); };
    return call(rt_func("__ftl_x_va_next"),
        {cast(addr_of(ap), ptr(ptr(char_type))), lit(c[0], int_type), lit(c[1], int_type), lit(size, long_type),
            lit(step, long_type),
            cast(addr_of(index(var_ref(tmp, loc), int_lit(0, long_type, loc), loc)), ptr(ptr(void_type))),
            lit(flags, int_type)},
        loc);
}

// The runtime's printf and scanf walk over slots by hand: where cursors can reach them they turn one into slots first.
bool PluginParser::formats() {
    if (!ext().cursors_ && !Ftlx::dynamic_image) return false;
    bool changed = false;
    SrcLoc loc{};
    for (const char* name : {"__ftl_vformat_out", "__ftl_vscan", "vsscanf"}) {
        Func* f = runtime_func(name);
        if (!f || !f->body || ext().imports.contains(f) || !ext().plain_.insert(f).second) continue;
        Override in_f(fn_, f);
        usize n = f->params.size();
        Var *fmt = f->params[n - 2], *ap = f->params[n - 1];
        Var* room = new_temp(array(long_type, 256), loc);
        Expr* first = cast(addr_of(index(var_ref(room, loc), int_lit(0, long_type, loc), loc)), ptr(long_type));
        Expr* plain = call(rt_func("__ftl_x_va_plain"),
            {var_ref(fmt, loc), var_ref(ap, loc), int_lit(StringView(name) != "__ftl_vformat_out", int_type, loc),
                first},
            loc);
        f->body = block_of({expr_stmt(assign(var_ref(ap, loc), plain), loc), f->body}, loc);
        changed = true;
    }
    return changed;
}

// Before the dispatchers are built: the entry of every function whose address is taken.
bool PluginParser::prepare_module() {
    bool assigned = prepare_assigned();
    if (!Ftlx::fn_addresses) return assigned;
    bool changed = Ftlx::dyn.none && !Ftlx::dyn.shared ? no_main() : dynamic();
    changed |= formats() | assigned;
    for (usize k = 0; k < func_by_id_.size(); ++k) {
        Func* f = func_by_id_[k];
        while (f->link) f = f->link;  // (a C and a C++ file declared it, each with its own types)
        if (k < ext().types_.size() && ext().types_[k] == f->ty && (ext().fns[k] == f || !ext().imports.contains(f)))
            continue;
        use(f);
        deduce_ret_now(f);
        if (k >= ext().types_.size()) ext().types_.resize(k + 1, nullptr), ext().fns.resize(k + 1, nullptr);
        ext().types_[k] = f->ty;
        if (i64 w = 0; Ftlx::itanium && gnu_member_slot(i64(k) + Ftlx::first_fn, w)) ext().member_slots[k] = w;
        const bool entry = !ext().imports.contains(f) && needs_marshalling(f->ty, 0);
        ext().fns[k] = entry ? entry_stub(f) : lets_exceptions_out(f) ? gnu_entry(f, k) : f;
        changed = true;
    }
    if (Ftlx::dyn.unit) unit_inline();
    for (; ext().variadics_built_ < ext().variadics_.size(); ++ext().variadics_built_) {
        VariadicCall v = ext().variadics_[ext().variadics_built_];
        marshal_call(v.fn, v.sig, v.fn->hidden, v.fn->fp_id);
        changed = true;
    }
    for (Func* f : ext().naked_) f->may_throw = exc_active_ != nullptr;
    return changed | gnu_frame_table();
}

// The functions a pointer of this type probably points to, if they are few: those of the type whose address the program
// takes. They are compared with and called directly, so that they can be inlined.
Vec<Func*> PluginParser::likely_targets(Type* fty, const String& key) {
    constexpr usize most = 4;  // (FTLC's own limit for calls it can inline)
    auto it = addr_taken_.find(key);
    if (fty->variadic || fty->noproto || it == addr_taken_.end()) return {};
    // (Not the runtime's own: nothing to gain, and a library would refer to them for no reason.)
    if (count_if(it->second, [](const Func* f) { return !f->runtime; }) > isize(most)) return {};
    Vec<Func*> r;
    for (Func* f : it->second)
        if (!f->runtime && f->body && !f->link && !f->ty->variadic && !f->ty->noproto && !ext().imports.contains(f)
            && (cxx() || f->ty->params.size() - f->hidden == fty->params.size()) && same_type(f->ty->base, fty->base))
            r.push_back(f);
    return r;
}

bool PluginParser::fill_dispatcher(
    Func* d, Type* fty, const String& key, bool open, const UnorderedMap<Func*, Vec<Type*>>& via_base) {
    const Vec<Func*> likely = open ? Vec<Func*>() : likely_targets(fty, key);
    const Pair<usize, usize> now{via_base.size() + 1, likely.size() + 1};
    if (exchange(ext().built_[d], now) == now) return false;
    write_dispatcher(d, fty, via_base, likely);
    return true;
}

void PluginParser::write_dispatcher(
    Func* d, Type* fty, const UnorderedMap<Func*, Vec<Type*>>& via_base, const Vec<Func*>& likely) {
    SrcLoc loc{};
    bool last = d->fp_id > d->hidden, guarded = via_base.empty() && !likely.empty();
    usize first = d->hidden + !last, end = last ? d->fp_id : d->params.size() - d->ty->variadic;
    // The call through the pointer. After comparisons it is a function of its own, marked cold: the optimizer then
    // moves the comparisons out of loops, and what remains is small enough to inline.
    Func* rest = d;
    if (guarded) {
        Func*& r = ext().rests_[d];
        if (!r) {
            r = internal_func(
                interner().intern(String(interner().name(d->name)) + ".rest"), d->ty->base, d->ty->params);
            r->hidden = d->hidden, r->fp_id = d->fp_id;
            r->attrs |= FnAttr::Cold | FnAttr::NoInline;
        }
        rest = r;
    }
    if (needs_marshalling(fty, 0)) marshal_call(rest, fty, first, end);
    else direct_call(rest, fty, first, end);
    if (guarded) {
        Override in_d(fn_, d);
        d->locals.resize(d->params.size());
        Stmt* out = mk_stmt(StmtKind::Block, loc);
        auto returned = [&](Func* f, usize from, usize to) {
            Expr* c = mk(ExprKind::Call, f->ty->base->is_aggregate() ? void_type : f->ty->base, loc);
            c->fn = f;
            use(f);
            if (d->hidden && from) c->args().push_back(var_node(d->params[0], d->params[0]->ty, loc));
            for (usize i = from; i < to; ++i) c->args().push_back(var_node(d->params[i], d->params[i]->ty, loc));
            Stmt* r = mk_stmt(StmtKind::Return, loc);
            Stmt* arm = mk_stmt(StmtKind::Block, loc);
            if (c->ty->kind == TypeKind::Void) arm->list().push_back(expr_stmt(c, loc));
            else r->expr = c;
            arm->list().push_back(r);
            return arm;
        };
        for (Func* f : likely) {
            Stmt* s = mk_stmt(StmtKind::If, loc);
            s->expr = bin(ExprKind::Eq, int_type, var_node(d->params[d->fp_id], long_type, loc), fn_word(f));
            s->body = returned(f, first, end);
            out->list().push_back(s);
        }
        out->list().push_back(returned(rest, 0, d->params.size()));
        d->body = out;
    }
    if (via_base.empty()) return;
    // A base class's function called through a derived class's member pointer: 'this' is the base's part.
    Override in_d(fn_, d);
    Var* self = d->params[first];
    Stmt* out = mk_stmt(StmtKind::Block, loc);
    for (const auto& [f, path] : via_base) {
        Expr* v = var_node(self, self->ty, loc);
        for (Type* cls : path) {
            u32 off = 0;
            if (Type* b = v->ty->base; b->is_class() && b->sd != cls->sd && is_base_of(b, cls, &off))
                v = cast(
                    bin(ExprKind::Sub, ptr(char_type), cast(v, ptr(char_type)), int_lit(off, long_type)), ptr(cls));
            else v = upcast(v, cls);
        }
        Stmt* s = mk_stmt(StmtKind::If, loc);
        s->expr = bin(ExprKind::Eq, int_type, var_node(d->params[d->fp_id], long_type, loc), fn_word(f));
        s->body = expr_stmt(bin(ExprKind::Assign, self->ty, var_node(self, self->ty, loc),
                                un(ExprKind::Cast, self->ty, v)), loc);
        out->list().push_back(s);
    }
    out->list().push_back(d->body);
    d->body = out;
}
}
}
