// exceptions are g++'s own objects, and two kinds of frames lead them over the border:
// ftlc's code looks at a flag after each call, g++'s is unwound.
#include "front/parser_impl.h"

namespace Ftl {
namespace {

// Whether calls out of ftlc's code, and into it, need frames.
bool PluginParser::ftlx_frames() {
    if (!Plugin::other_std || !(prog_.cxx || unit_langs_)) return false;
    init_exceptions();
    return true;
}

// A function of libstdc++ or libgcc that throws nothing, by its symbol.
Func* PluginParser::ftlx_gnu_fn(const char* symbol, Type* ret, ListRef<Type*> ps) {
    Func*& known = ext().gnu_fns_[symbol];
    if (known) return known;
    Func* f = known = internal_func(interner().intern("__ftlx_gnu." + String(symbol)), ret, ps);
    f->is_noexcept = f->strict_noexcept = true;
    ftlx_import(f, symbol);
    return f;
}
Expr* PluginParser::ftlx_gnu_call(const char* symbol, Type* ret, ListRef<Type*> ps, Vec<Expr*> args, SrcLoc loc) {
    return call(ftlx_gnu_fn(symbol, ret, ps), std::move(args), loc);
}
Expr* PluginParser::ftlx_gnu_globals(SrcLoc loc) { return ftlx_gnu_call("__cxa_get_globals", ptr(void_type), {}, {}, loc); }

// __ftl_exc_obj is the address behind the header of the unwinder, 32 bytes.
Expr* PluginParser::ftlx_gnu_header(Expr* obj, SrcLoc loc) {
    return cast(bin(ExprKind::Sub, long_type, cast(obj, long_type), int_lit(32, long_type)), ptr(void_type));
}

// throw: the object is libstdc++'s from the start; when it has its value it gets its type, its destructor and the state of one that was thrown.
Expr* PluginParser::ftlx_gnu_exc_alloc(Var* p, Type* t, SrcLoc loc) {
    if (t->align > 16) fatal(loc, "-stdlib=libstdc++: an exception of a type with an alignment of more than 16");
    return assign(var_ref(p, loc),
        cast(
            ftlx_gnu_call("__cxa_allocate_exception", ptr(void_type), {ulong_type}, {int_lit(t->size ? t->size : 1, ulong_type, loc)}, loc), ptr(t)));
}
Expr* PluginParser::ftlx_gnu_thrown(Var* p, Type* t, SrcLoc loc) {
    Expr* drop = int_lit(0, ptr(void_type), loc);
    if (t->is_owning() || (t->is_struct() && full_dtor(t))) {
        Func*& known = ext().gnu_drops_[type_key(t)];
        if (!known) {
            Func* f = known = internal_func(interner().intern("__ftlx_drop<" + type_key(t) + ">"), void_type, {ptr(void_type)});
            f->is_noexcept = f->strict_noexcept = true;
            Override in_f(fn_, f);
            Override no_check(no_exc_check_, true);
            f->locals.resize(f->params.size());
            f->body = block_of({expr_stmt(destroy_any(deref(cast(var_ref(f->params[0], loc), ptr(t)), loc)), loc)}, loc);
        }
        drop = cast(func_address(known, loc), ptr(void_type));
    }
    Type* const v = ptr(void_type);
    Expr* e = ftlx_gnu_call("__cxa_init_primary_exception", v, {v, v, v},
                            {cast(var_ref(p, loc), v), cast(addr_of(var_ref(ftlx_gnu_type_info(t), loc)), v), drop}, loc);
    return comma(cast(e, void_type), call(ftlx_rt("__ftl_x_e_thrown"), {cast(var_ref(p, loc), v), ftlx_gnu_globals(loc)}, loc));
}
// throw;
Expr* PluginParser::ftlx_gnu_rethrow(SrcLoc loc) {
    Expr* e = assign(var_ref(exc_obj_, loc), call(ftlx_rt("__ftl_x_e_again"), {ftlx_gnu_globals(loc)}, loc));
    Expr* none = bin(ExprKind::Eq, int_type, cast(var_ref(exc_obj_, loc), long_type), int_lit(0, long_type));
    e = comma(e, when(none, ftlx_gnu_call("_ZSt9terminatev", void_type, {}, {}, loc), loc));
    return comma(e, assign(var_ref(exc_type_, loc), int_lit(1, int_type, loc)));
}
// The object a handler for 'base' gets: its address; for a pointer the address of a copy, which may point to a base.
Expr* PluginParser::ftlx_gnu_caught_object(Type* base, SrcLoc loc) {
    Type* const v = ptr(void_type);
    Expr* at = call(ftlx_rt("__ftl_x_e_at"), {var_ref(exc_obj_, loc), cast(addr_of(var_ref(ftlx_gnu_type_info(base), loc)), v)}, loc);
    if (!base->is_ptr() || base->mem_of) return cast(at, ptr(base));
    Var* slot = new_temp(long_type, loc);
    return cast(comma(assign(var_ref(slot, loc), cast(at, long_type)), addr_of(var_ref(slot, loc))), ptr(base));
}
Expr* PluginParser::ftlx_gnu_begin_catch(SrcLoc loc) {
    Type* const v = ptr(void_type);
    return cast(ftlx_gnu_call("__cxa_begin_catch", v, {v}, {ftlx_gnu_header(var_ref(exc_obj_, loc), loc)}, loc), long_type);
}
Expr* PluginParser::ftlx_gnu_end_catch(SrcLoc loc) { return ftlx_gnu_call("__cxa_end_catch", void_type, {}, {}, loc); }

// Upstream's std::exception_ptr, which its text for coroutines uses, holds the object thrown first, as libstdc++'s does, and libstdc++ counts.
Expr* PluginParser::ftlx_gnu_held(Expr* obj, SrcLoc loc) { return call(ftlx_rt("__ftl_x_e_held"), {cast(obj, ptr(void_type))}, loc); }
Expr* PluginParser::ftlx_gnu_count(Expr* obj, bool more, SrcLoc loc) {
    Var* w = new_temp(ptr(void_type), loc);
    Expr* c = ftlx_gnu_call(more ? "_ZNSt15__exception_ptr13exception_ptr9_M_addrefEv" : "_ZNSt15__exception_ptr13exception_ptr10_M_releaseEv",
        void_type, {ptr(void_type)}, {cast(addr_of(var_ref(w, loc)), ptr(void_type))}, loc);
    return comma(assign(var_ref(w, loc), ftlx_gnu_held(obj, loc)),
        when(bin(ExprKind::Ne, int_type, cast(var_ref(w, loc), long_type), int_lit(0, long_type)), c, loc));
}
Expr* PluginParser::ftlx_gnu_rethrow_held(Expr* held, Type* pt, SrcLoc loc) {
    Func*& f = ext().gnu_fns_["__ftlx_throw_held"];
    if (!f) {
        Func* made = f = internal_func(interner().intern("__ftlx_throw_held"), void_type, {ptr(void_type)});
        ftlx_import(made, "_ZSt17rethrow_exceptionNSt15__exception_ptr13exception_ptrE");
    }
    Var* w = new_temp(ptr(void_type), loc);
    Expr* seq = assign(var_ref(w, loc), member(held->is_lvalue() ? held : materialize(held), member_off(pt, HookId::exc_obj), ptr(void_type)));
    return comma(seq, call(f, {cast(addr_of(var_ref(w, loc)), ptr(void_type))}, loc));
}

// In place of upstream's functions over all types of exceptions, and of its end of the program.
void PluginParser::ftlx_gnu_exc_finish() {
    SrcLoc loc{};
    Type* const v = ptr(void_type);
    if (!ext().caught_) ext().caught_ = new_global("__ftlx_caught", array(long_type, 1));
    Vec<FtlxWord> w{0};
    for (Type* t : exc_types_) w.push_back(ftlx_gnu_type_info(t));
    ftlx_data_words(ext().caught_, w);
    ext().caught_->has_init = ext().caught_->referenced = true;
    {
        Override in(fn_, exc_isa_);
        Expr* type = index(var_ref(ext().caught_, loc), var_ref(exc_isa_->params[1], loc), loc);
        // (asked while the exception is on its way, and it calls type_info's functions: they must not see the flag)
        Var* r = new_temp(int_type, loc);
        auto flag = [&](int on) { return assign(var_ref(exc_active_, loc), int_lit(on, int_type)); };
        Expr* found = assign(var_ref(r, loc), call(ftlx_rt("__ftl_x_e_isa"), {var_ref(exc_obj_, loc), cast(type, v)}, loc));
        exc_isa_->body = block_of(
            {expr_stmt(flag(0), loc), expr_stmt(found, loc), expr_stmt(flag(1), loc), return_of(cast(var_ref(r, loc), long_type), loc)}, loc);
    }
    {
        Override in(fn_, exc_free_);  // (libstdc++ counts)
        exc_free_->body = block_of({}, loc);
    }
    if (Func* f = prog_.uncaught) {
        // It is told of the exception first, for std::set_terminate's functions and the message.
        Override in(fn_, f);
        Override no_check(no_exc_check_, true);
        f->params.clear(), f->locals.clear(), f->lazy = nullptr;
        // (the flag is set, but a function that looks at it takes it to be clear when it is entered)
        Expr* any = bin(ExprKind::Ne, int_type, cast(var_ref(exc_obj_, loc), long_type), int_lit(0, long_type));
        f->body = block_of({expr_stmt(when(any, comma(assign(var_ref(exc_active_, loc), int_lit(0, int_type)), ftlx_gnu_begin_catch(loc)), loc), loc),
                            expr_stmt(ftlx_gnu_call("_ZSt9terminatev", void_type, {}, {}, loc), loc)}, loc);
    }
    ftlx_exc_outside();
}

// Machine code of pieces of text and calls of functions between them.
void PluginParser::ftlx_code_text(FtlxCode& c, StringView text) {
    String out;
    if (String err = assemble_att(text, out); !err.empty()) fatal(SrcLoc{}, "internal: ftlx asm: {}", err);
    c.bytes += out;
}
void PluginParser::ftlx_code_call(FtlxCode& c, Func* f) {
    use(f);
    c.bytes += '\xE8';
    c.refs.push_back({f, nullptr, 0, u32(c.bytes.size()), 'j'});
    c.bytes.append(4, '\0');
}
// lsda: the table that names the place an exception continues at; null: it only passes.
Func* PluginParser::ftlx_code_frame(StringView name, Type* ret, ListRef<Type*> ps, FtlxCode&& c, Var* lsda, bool saves) {
    Func* f = internal_func(interner().intern(name), ret, ps);
    const i64 size = i64(c.bytes.size());
    lx_.strings.push_back(std::move(c.bytes));
    if (!c.refs.empty()) prog_.asm_refs[i64(lx_.strings.size() - 1)] = std::move(c.refs);
    f->body = asm_defined_body(f, lx_.strings.size() - 1);
    f->referenced = true;
    (void)func_id(f, long_type);  // (under no function's type: a call through a pointer doesn't look for it)
    ext().frames_.push_back({f, size, lsda, saves});
    return f;
}

// The functions that turn one form into the other; the frames call them.
Func* PluginParser::ftlx_gnu_half(const char* name, bool takes) {
    Func*& f = ext().gnu_fns_[name];
    if (f) return f;
    SrcLoc loc{};
    Type* const v = ptr(void_type);
    f = takes ? internal_func(interner().intern(name), long_type, {v}) : internal_func(interner().intern(name), long_type, {});
    Func* const made = f;
    made->is_noexcept = made->strict_noexcept = true;
    Override in(fn_, made);
    Override no_check(no_exc_check_, true);
    auto address = [&](const char* symbol) { return ftlx_fn_word(ftlx_gnu_fn(symbol, void_type, {v})); };
    auto set = [&](Var* g, Expr* e) { return expr_stmt(assign(var_ref(g, loc), e), loc); };
    auto when_then = [&](Expr* cond, Vec<Stmt*> list) {
        Stmt* s = mk_stmt(StmtKind::If, loc);
        s->expr = cond, s->body = block_of({}, loc);
        s->body->list().assign(list.begin(), list.end());
        return s;
    };
    const StringView n = name;
    Vec<Stmt*> body;
    if (n == "__ftlx_landed") {  // an exception of g++'s code has come: 0, or where one that isn't C++'s goes on
        Expr* ours = bin(ExprKind::Ne, int_type, call(ftlx_rt("__ftl_x_e_class"), {var_ref(made->params[0], loc)}, loc), int_lit(0, int_type));
        Expr* obj = cast(bin(ExprKind::Add, long_type, cast(var_ref(made->params[0], loc), long_type), int_lit(32, long_type)), v);
        body = {when_then(ours, {set(exc_obj_, obj), set(exc_type_, int_lit(1, int_type)), set(exc_active_, int_lit(1, int_type)),
                                    return_of(int_lit(0, long_type), loc)}),
            return_of(address("_Unwind_Resume"), loc)};
        // the header of the exception a function of ftlc has left, called from this address; 0: none, or that is one of this file's frames, which
        // look at the flag
    } else if (n == "__ftlx_left") {
        Expr* none = bin(ExprKind::Eq, int_type, var_ref(exc_active_, loc), int_lit(0, int_type));
        Expr* own = call(ftlx_rt("__ftl_x_e_ours"),
            {cast(addr_of(var_ref(ftlx_gnu_frames(), loc)), ptr(long_type)), cast(var_ref(made->params[0], loc), long_type)}, loc);
        body = {when_then(none, {return_of(int_lit(0, long_type), loc)}),
            when_then(bin(ExprKind::Ne, int_type, own, int_lit(0, int_type)), {return_of(int_lit(0, long_type), loc)}),
            set(exc_active_, int_lit(0, int_type)), return_of(cast(ftlx_gnu_header(var_ref(exc_obj_, loc), loc), long_type), loc)};
    } else if (n == "__ftlx_raiser") {
        body = {return_of(address("_Unwind_RaiseException"), loc)};
    } else {  // __ftlx_nobody: no frame of g++'s catches it
        body = {expr_stmt(cast(ftlx_gnu_call("__cxa_begin_catch", v, {v}, {var_ref(made->params[0], loc)}, loc), void_type), loc),
                expr_stmt(ftlx_gnu_call("_ZSt9terminatev", void_type, {}, {}, loc), loc), return_of(int_lit(0, long_type), loc)};
    }
    made->body = block_of({}, loc);
    made->body->list().assign(body.begin(), body.end());
    return made;
}

// The table that sends every exception to one place: LSDA of a "catch (...)" over the whole function, whose landing is 1 behind the start of the code in 'to'.
Var* PluginParser::ftlx_gnu_lsda(bool saves) {
    Var*& g = ext().lsda_[saves];
    if (g) return g;
    Var* const made = g = new_global(saves ? "__ftlx_lsda_saves" : "__ftlx_lsda", array(long_type, 1));
    made->has_init = made->referenced = true;
    FtlxCode c;
    ftlx_code_text(c, "nop\nmovq %rax, %rdi\npushq %rax\npushq %rax\n");
    ftlx_code_call(c, ftlx_gnu_half("__ftlx_landed", true));
    // (an unwinding that isn't an exception, as pthread_cancel's, goes on from here)
    ftlx_code_text(c, "testq %rax, %rax\nje 1f\npopq %rdi\npopq %rdi\ncall *%rax\n1:\n" +
                          String(saves ? "leaq -16(%rbp), %rsp\npopq %r12\npopq %rbx\npopq %rbp\nret\n" : "leave\nret\n"));
    Func* land = ftlx_code_frame(saves ? "__ftlx_land_saves" : "__ftlx_land", void_type, {}, std::move(c), nullptr, saves);
    // LPStart, aligned (0x50): land; types: absolute (0), their end 22 behind; calls: uleb128 (1), 7 bytes: from 0, 0xfffffff long, landing 1,
    // action 1; the action: type 1, no other; the type: 0, catch (...)
    ftlx_data_words(made, {0x50, land, i64(0xffff'ff00'0701'1600), i64(0x0001'0101'7f), 0});
    return made;
}

// In place of a jump to the function at the last argument: a call from a frame.
Func* PluginParser::ftlx_gnu_jump(const String& shape, Type* ret, ListRef<Type*> ps, usize stack, const char* reg) {
    const String name = "__ftlx_call<" + shape + ">";
    if (Func* known = ext().fns_[name]) return known;
    FtlxCode c;
    String text = "pushq %rbp\nmovq %rsp, %rbp\n";
    if (stack) text += "subq $" + std::to_string((stack + 1) / 2 * 16) + ", %rsp\n";
    for (usize k = 0; k < stack; ++k) text += "movq " + std::to_string(16 + 8 * k) + "(%rbp), %r11\nmovq %r11, " + std::to_string(8 * k) + "(%rsp)\n";
    text += reg ? "call *%" + String(reg) : "movq " + std::to_string(16 + 8 * stack) + "(%rbp), %r11\ncall *%r11";
    ftlx_code_text(c, text + "\nleave\nret\n");
    Func* f = ftlx_code_frame(name, ret, ps, std::move(c), ftlx_gnu_lsda(false), false);
    ext().naked_.push_back(f);
    return ext().fns_[name] = f;
}
Func* PluginParser::ftlx_gnu_icall(const char* text, ListRef<Type*> ps) {
    static constexpr const char* name = "__ftlx_icall";
    if (Func* known = ext().fns_[name]) return known;
    FtlxCode c;
    ftlx_code_text(c, text);
    Func* f = ftlx_code_frame(name, void_type, ps, std::move(c), ftlx_gnu_lsda(true), true);
    ext().naked_.push_back(f);
    return ext().fns_[name] = f;
}

// Whether an exception of f's may come out where g++'s code called it, as far as is known while parsing.
bool PluginParser::ftlx_leaves(const Func* f) {
    return !f->is_noexcept && !f->c_runtime && !(f->attrs & FnAttr::Naked) && !ext().imports.contains(const_cast<Func*>(f)) && ftlx_frames();
}
// What stands for f, number k, outside: an ordinary function that calls f and, if f leaves an exception, jumps to __ftlx_raise as if it had been
// called in its place.
Func* PluginParser::ftlx_gnu_entry(Func* f, usize k) {
    SrcLoc loc{};
    Type* const rt = f->ty->base->is_aggregate() ? void_type : f->ty->base->kind == TypeKind::Ref ? ptr(f->ty->base->base) : f->ty->base;
    Func* const out = internal_func(interner().intern("__ftlx_out." + std::to_string(k) + "." + String(interner().name(f->name))), rt, f->ty->params);
    Override in(fn_, out);
    Override no_check(no_exc_check_, true);
    Override keep_ret(ret_slot_, static_cast<Var*>(nullptr));
    out->locals.resize(out->params.size());
    Expr* c = mk(ExprKind::Call, rt, loc);
    c->fn = f, c->bit_offset = Plugin::call_stays;  // (f's own variables would keep the jump from being one)
    use(f);
    for (Var* p : out->params) c->args().push_back(var_node(p, p->ty, loc));
    Stmt *thrown = mk_stmt(StmtKind::If, loc), *raise = mk_stmt(StmtKind::Return, loc);
    raise->expr = mk(ExprKind::Call, rt, loc);
    raise->expr->fn = ftlx_gnu_raise_as(rt), raise->expr->bit_offset = Expr::musttail_call;
    thrown->expr = bin(ExprKind::Ne, int_type, var_ref(exc_active_, loc), int_lit(0, int_type)), thrown->body = raise;
    if (rt->kind == TypeKind::Void) {
        out->body = block_of({expr_stmt(c, loc), thrown, mk_stmt(StmtKind::Return, loc)}, loc);
    } else {
        Var* r = new_temp(rt, loc);
        out->body = block_of({expr_stmt(assign(var_ref(r, loc), c), loc), thrown, return_of(var_ref(r, loc), loc)}, loc);
    }
    ext().outs_.push_back({k, f});
    return out;
}
// Entered as by a call from outside. (One for each type of result: a jump to it has to return the same.)
Func* PluginParser::ftlx_gnu_raise_as(Type* result) {
    const String name = "__ftlx_raise<" + type_key(result) + ">";
    if (Func* known = ext().fns_[name]) return known;
    FtlxCode c;
    ftlx_code_text(c, "pushq %rbp\nmovq %rsp, %rbp\nsubq $16, %rsp\nmovq 8(%rbp), %rdi\n");
    ftlx_code_call(c, ftlx_gnu_half("__ftlx_left", true));
    ftlx_code_text(c, "testq %rax, %rax\njne 1f\nleave\nret\n1:\n");
    ftlx_gnu_raise(c, "-8(%rbp)");
    Func* f = ftlx_code_frame(name, result, {}, std::move(c), nullptr, false);
    use(f);
    return ext().fns_[name] = f;
}
// rax: the header. at: where it can be kept.
void PluginParser::ftlx_gnu_raise(FtlxCode& c, const char* at) {
    ftlx_code_text(c, "movq %rax, " + String(at) + "\n");
    ftlx_code_call(c, ftlx_gnu_half("__ftlx_raiser", false));
    ftlx_code_text(c, "movq " + String(at) + ", %rdi\ncall *%rax\nmovq " + String(at) + ", %rdi\n");
    ftlx_code_call(c, ftlx_gnu_half("__ftlx_nobody", true));
    ftlx_code_text(c, "ud2\n");
}

// The unwind table of all these frames, in the form of .eh_frame; the link makes the header that the unwinder looks for (elf.cpp). They all have rbp.
bool PluginParser::ftlx_gnu_frame_table() {
    if (ext().frames_.size() == ext().frames_filled_) return false;
    ext().frames_filled_ = ext().frames_.size();
    auto bytes = [](std::initializer_list<int> b) { u64 v = 0; int k = 0; for (int x : b) v |= u64(u8(x)) << (8 * k++); return i64(v); };
    Type* const v = ptr(void_type);
    // CIE: length 44, id 0, version 1, "zPLR", 1, -8, return address 16, 11 bytes (in 6): personality, how the LSDA and addresses are written
    // (absolute); the CFA is rbp + 16, rbp at -16, the return address at -8
    Vec<FtlxWord> w{44, bytes({1, 'z', 'P', 'L', 'R', 0, 1, 0x78}), bytes({16, 0x8b, 0x80, 0x80, 0x80, 0x80, 0, 0}),
        ftlx_gnu_fn("__gxx_personality_v0", int_type, {v}), bytes({0, 0, 0x0c, 6, 16, 0x86, 2, 0x90}), 1};
    for (const FtlxFrame& x : ext().frames_) {
        // FDE: length 44, the distance to the CIE, the code, its size, 8 bytes (in 8), the LSDA; icall keeps rbx at -24 and r12 at -32
        const i64 at = i64(w.size() * 8 + 4);
        for (const FtlxWord& y :
            {FtlxWord(44 | at << 32), FtlxWord(x.f), FtlxWord(x.size), FtlxWord(bytes({0x88, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0})),
                x.lsda ? FtlxWord(x.lsda) : FtlxWord(0), FtlxWord(x.saves ? bytes({0x83, 3, 0x8c, 4}) : 0)})
            w.push_back(y);
    }
    w.push_back(0);
    ftlx_data_words(ftlx_gnu_frames(), w);
    return true;
}
Var* PluginParser::ftlx_gnu_frames() {
    if (!ext().frame_table_) {
        ext().frame_table_ = new_global("__ftlx_frames", array(long_type, 1));
        ext().frame_table_->has_init = ext().frame_table_->referenced = true;
        ext().frames = ext().frame_table_;
    }
    return ext().frame_table_;
}

// ftlx_entry_common with a way out if the function throws.
Func* PluginParser::ftlx_gnu_entry_common() {
    static constexpr const char* name = "__ftlx_entry_out";
    if (Func* known = ext().fns_[name]) return known;
    FtlxCode c;
    ftlx_code_text(c, String(ftlx_entry_in) + "movq 8(%rbp), %rdi\n");
    ftlx_code_call(c, ftlx_gnu_half("__ftlx_left", true));
    ftlx_code_text(c, "testq %rax, %rax\njne 9f\n" + String(ftlx_entry_out) + "9:\n");
    ftlx_gnu_raise(c, "(%rsp)");
    return ext().fns_[name] = ftlx_code_frame(name, void_type, {}, std::move(c), nullptr, false);
}

}
}
