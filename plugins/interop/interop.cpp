#pragma once
// Function pointers that are addresses, and shared libraries: code of other compilers and FTLC's in one process.
// The table at the end is where FTLC calls it (src/plugin/hooks.h).
#include "interop/interop.h"
#include "interop/parser.h"
#include "interop/names.cpp"
#include "interop/cxx_names.cpp"
#include "interop/templates.cpp"
#include "interop/fnptr.cpp"
#include "interop/dynamic.cpp"
#include "interop/system.cpp"
#include "interop/own.cpp"
#include "interop/stdio.cpp"
#include "interop/complex.cpp"
#include "interop/classes.cpp"
#include "interop/lower.cpp"
#include "interop/elf.cpp"
#include "interop/driver.cpp"

namespace Ftl {
namespace {

using P = PluginParser;

constexpr Plugin::Hooks interop_hooks = {
    .option = ftlx_option,
    .options = ftlx_link_inputs,
    .flags = ftlx_flags,
    .key = ftlx_key_libraries,
    .tokens = [](LexResult& lx, usize from, bool) { P::ftlx_visibility(lx, from); },
    .declared = [](Parser& p, Var* v, u32 ns, bool is_inline, bool local) {
        local ? P::of(p).ftlx_note_extern(v, ns) : P::of(p).ftlx_note_global(v, is_inline);
    },
    .elsewhere = [](Parser& p, const Func* f, StringView n) { return P::of(p).ftlx_not_c_library(f, n); },
    .put_function = [](Parser& p, Var* in, u32 offset, i64 id) { P::of(p).ftlx_put_fn(in, offset, id); },
    .function_var = [](Parser& p, i64 id) { return P::of(p).ftlx_fn_var(id); },
    .function_of = [](const Program& p, const Var* v) -> i64 {
        const auto& vars = ext(p).fn_vars;
        const auto f = v ? vars.find(v) : vars.end();
        return f == vars.end() ? 0 : Ftlx::first_fn + i64(f->second);
    },
    .call = [](Parser& p, Func* f, Vec<Expr*>& args, SrcLoc loc) { return P::of(p).ftlx_call_outside(f, args, loc); },
    .callee = [](Parser& p, Func* f, SrcLoc loc) {
        if (!Ftlx::dyn.system || !f->c_runtime || f->cls || P::of(p).in_runtime() || !P::of(p).x87_ld()) return f;
        Func* own = P::of(p).ftlx_complex_long(f, loc);
        return own ? own : f;
    },
    .builtin = [](Parser& p, StringView name, SrcLoc loc) {
        Expr* e = P::of(p).ftlx_assigned_print(name, loc);
        return e ? e : P::of(p).ftlx_complex_builtin(name, loc);
    },
    .stdio = [](Parser& p, StringView name, Vec<Expr*>& args, SrcLoc loc, Expr*& made) { return P::of(p).ftlx_stdio(name, args, loc, made); },
    .complex = [](const Type* t) { return ftlx_complex(t) != FtlxComplex::No; },
    .complex_type = [](Parser& p, Type* part) -> Type* {
        const char* name = P::of(p).ftlx_cplx_name(part);
        return name ? P::of(p).ftlx_runtime_tag(name) : nullptr;
    },
    .complex_make = [](Parser& p, Type* t, Expr* re, Expr* im, SrcLoc loc) { return P::of(p).ftlx_complex_make(t, re, im, loc); },
    .to_complex = [](Parser& p, Expr* e, Type* t) { return P::of(p).ftlx_to_complex(e, t); },
    .complex_function = [](Parser& p, StringView name, const Vec<Expr*>& args) { return P::of(p).ftlx_complex_runtime(name, args); },
    .call_variadic = [](Parser& p, Expr* fp, Type* fty, Vec<Expr*>& args, SrcLoc loc) { return P::of(p).ftlx_call_variadic(fp, fty, args, loc); },
    .next_argument = [](Parser& p, Expr* ap, Type* t, i64 step, SrcLoc loc) { return P::of(p).ftlx_va_next(ap, t, step, loc); },
    .dispatcher = [](Parser& p, Func* d, Type* fty, const String& key, bool open, const UnorderedMap<Func*, Vec<Type*>>& via_base) {
        return P::of(p).ftlx_dispatch(d, fty, key, open, via_base);
    },
    .named = [](Parser& p, const Type* t, StructDef* owner, u32 name, bool alias) {
        alias ? P::of(p).ftlx_note_typedef(t, name) : P::of(p).ftlx_note_enum(t, owner, name);
    },
    .member = [](Parser& p, const Func* f, const Var* v, StructDef* of, u32 name) {
        f ? P::of(p).ftlx_note_inline(f, true) : P::of(p).ftlx_note_member(v, of, name);
    },
    .instance = [](Parser& p, const Func* f, const Var* v, TemplateDef* td, const Vec<TArg>& args) { P::of(p).ftlx_note_instance(f, v, td, args); },
    .specialized = [](Parser& p, Type* cls, Func* f, Var* v, usize from, bool is_inline) {
        if (v) return P::of(p).ftlx_note_special(cls, v, from);
        if (!cls) from ? P::of(p).ftlx_note_special(f, from) : P::of(p).ftlx_note_special(f, is_inline);
        for (const Type* c = cls; c && c->is_struct(); c = c->sd->outer)
            if (c->sd->tmpl) P::of(p).ftlx_note_special(f, from);
        return false;
    },
    .late_value = [](Parser& p, const Var* v) { P::of(p).ext().late_members_.insert(v); },
    .type_info = [](Parser& p, Var* g, Type* t) { P::of(p).ext().typeids_[g] = t; },
    .instantiate = [](Parser& p, usize at) { return P::of(p).ftlx_instantiate_member(at); },
    .instantiate_function = [](Parser& p, Type* cls, u32 name, Type* fty) {
        if (!Plugin::instantiating) return false;
        cls ? P::of(p).ftlx_instantiate(cls, name, fty) : P::of(p).ftlx_instantiate(name);
        return true;
    },
    .instantiate_template = [](Parser& p, TemplateDef* m, const Vec<TArg>& args, bool explicitly) {
        if (!explicitly) return P::of(p).ftlx_define_special(m, args), true;
        return Plugin::instantiating && P::of(p).ftlx_instantiate(m, args);
    },
    .instantiated = [](Parser& p, Func* f, bool member) { return member ? P::of(p).ftlx_instantiates(f) : P::of(p).ftlx_instantiated(f) != nullptr; },
    .store_class = [](Parser& p, Type* cls, Expr* obj) { return P::of(p).ftlx_store_words(cls, obj); },
    .class_place = [](Parser& p, Type* from, Var* v, SrcLoc loc) { return P::of(p).ftlx_place(from, v, loc); },
    .finish_classes = [](Parser& p) { P::of(p).ftlx_finish_polymorphism(); },
    .exc_alloc = [](Parser& p, Var* v, Type* t, SrcLoc loc) { return P::of(p).ext().marking_ ? nullptr : P::of(p).ftlx_exc_alloc(v, t, loc); },
    .exc_number = [](Parser& p, int id) { return P::of(p).ftlx_exc_number(id); },
    .exc_current = [](Parser& p) { P::of(p).ftlx_exc_current(); },
    .exc_finish = [](Parser& p) { P::of(p).ftlx_exc_finish(); },
    .may_raise = [](Parser& p, const Func* f) { return P::ftlx_may_raise(f) && f != P::of(p).ext().aside_; },
    .callable = [](Parser& p, Type* cls, Type* fty, i64 number) { return P::of(p).ftlx_callable(cls, fty, number); },
    .callable_entry = [](Parser& p, Func* d, Stmt* body, usize entry) { P::of(p).ftlx_callable_entry(d, body, entry); },
    .finished = [](Parser& p) { P::of(p).ftlx_finish(); },
    .start_code = [](Parser& p) { P::of(p).ftlx_init_once(); },
    .finish = [](Parser& p) { return P::of(p).ftlx_prepare(); },
    .globals = IR::ftlx_data,
    .functions = IR::ftlx_entries,
    .global_addr = [](IR::Lowerer& l, i64 id) { return static_cast<IR::PluginLowerer&>(l).ftlx_outside_addr(id); },
    .function_addr = [](IR::Lowerer& l, i64 id, const Type*) { return static_cast<IR::PluginLowerer&>(l).ftlx_function_addr(id); },
    .constant_load = IR::ftlx_address_load,
    .live = Backend::ftlx_mark,
    .image = Backend::ftlx_dynamic_segment,
    .function_at = [](const IR::Module& m, i64 id) -> i64 {
        const IR::Function* f = id < 0 ? nullptr : ext(m).fns[usize(id - Ftlx::first_fn)];
        return f ? f->text_pos : -1;
    },
};

}
}

FTLC_PLUGIN({.name = "interop", .hooks = &Ftl::interop_hooks})
