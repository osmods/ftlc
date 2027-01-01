#pragma once
// Function pointers that are addresses, and shared libraries: code of other compilers and FTLC's in one process.
// The table at the end says which function answers which of FTLC's hooks, by the topics of src/plugin/hooks.h.
#include "interop/interop.h"
#include "interop/parser.h"
#include "interop/names.cpp"
#include "interop/fnptr.cpp"
#include "interop/dynamic.cpp"
#include "interop/system.cpp"
#include "interop/own.cpp"
#include "interop/stdio.cpp"
#include "interop/complex.cpp"
#include "interop/lower.cpp"
#include "interop/elf.cpp"
#include "interop/driver.cpp"

namespace Ftl {
namespace {

using P = PluginParser;

// Which topics are on (src/plugin/hooks.h), by the modes the command line asks for.
void ftlx_topics() {
    Plugin::function_pointers.on = Ftlx::fn_addresses;
    Plugin::shared.on = Ftlx::dynamic_image;
}

constexpr Plugin::Hooks interop_hooks = {
    .driver = {
        .on = true,
        .option = ftlx_option,
        .options = [](Options& o, i64) {
            ftlx_link_inputs(o);
            ftlx_topics();
        },
        .flags = [](const LinkFlags& l) {
            ftlx_flags(l);
            ftlx_topics();
        },
        .key = ftlx_key_libraries,
    },
    .source = {
        .on = true,
        .tokens = [](LexResult& lx, usize from, bool) { P::ftlx_visibility(lx, from); },
    },
    .whole = {
        .on = true,
        .finish = [](Parser& p) { return P::of(p).ftlx_prepare(); },
        .globals = IR::ftlx_data,
        .functions = IR::ftlx_entries,
        .image = Backend::ftlx_dynamic_segment,
    },
    .calls = {
        .on = true,
        .target = [](Parser& p, Func* f, SrcLoc loc) {
            if (!Ftlx::dyn.system || !f->c_runtime || f->cls || P::of(p).in_runtime() || !P::of(p).x87_ld()) return f;
            Func* own = P::of(p).ftlx_complex_long(f, loc);
            return own ? own : f;
        },
        .make = [](Parser& p, Func* f, Vec<Expr*>& args, SrcLoc loc) { return P::of(p).ftlx_call_outside(f, args, loc); },
        .builtin = [](Parser& p, StringView name, SrcLoc loc) {
            Expr* e = P::of(p).ftlx_assigned_print(name, loc);
            return e ? e : P::of(p).ftlx_complex_builtin(name, loc);
        },
        .stdio = [](Parser& p, StringView name, Vec<Expr*>& args, SrcLoc loc, Expr*& made) { return P::of(p).ftlx_stdio(name, args, loc, made); },
    },
    .function_pointers = {
        .put = [](Parser& p, Var* in, u32 offset, i64 id) { P::of(p).ftlx_put_fn(in, offset, id); },
        .variable = [](Parser& p, i64 id) { return P::of(p).ftlx_fn_var(id); },
        .number = [](const Program& p, const Var* v) -> i64 {
            const auto& vars = ext(p).fn_vars;
            const auto f = v ? vars.find(v) : vars.end();
            return f == vars.end() ? 0 : Ftlx::first_fn + i64(f->second);
        },
        .dispatcher = [](Parser& p, Func* d, Type* fty, const String& key, bool open, const UnorderedMap<Func*, Vec<Type*>>& via_base) {
            return P::of(p).ftlx_dispatch(d, fty, key, open, via_base);
        },
        .call_variadic = [](Parser& p, Expr* fp, Type* fty, Vec<Expr*>& args, SrcLoc loc) { return P::of(p).ftlx_call_variadic(fp, fty, args, loc); },
        .next_argument = [](Parser& p, Expr* ap, Type* t, i64 step, SrcLoc loc) { return P::of(p).ftlx_va_next(ap, t, step, loc); },
        .address = [](IR::Lowerer& l, i64 id, const Type*) { return static_cast<IR::PluginLowerer&>(l).ftlx_function_addr(id); },
        .constant_load = IR::ftlx_address_load,
        .position = [](const IR::Module& m, i64 id) -> i64 {
            const IR::Function* f = id < 0 ? nullptr : ext(m).fns[usize(id - Ftlx::first_fn)];
            return f ? f->text_pos : -1;
        },
    },
    .shared = {
        .declared = [](Parser& p, Var* v, u32 ns, bool, bool local) { local ? P::of(p).ftlx_note_extern(v, ns) : P::of(p).ftlx_note_global(v); },
        .elsewhere = [](Parser& p, const Func* f, StringView n) { return P::of(p).ftlx_not_c_library(f, n); },
        .address = [](IR::Lowerer& l, i64 id) { return static_cast<IR::PluginLowerer&>(l).ftlx_outside_addr(id); },
        .live = Backend::ftlx_mark,
    },
    .complex_types = {
        .on = true,
        .is = [](const Type* t) { return ftlx_complex(t) != FtlxComplex::No; },
        .type = [](Parser& p, Type* part) -> Type* {
            const char* name = P::of(p).ftlx_cplx_name(part);
            return name ? P::of(p).ftlx_runtime_tag(name) : nullptr;
        },
        .make = [](Parser& p, Type* t, Expr* re, Expr* im, SrcLoc loc) { return P::of(p).ftlx_complex_make(t, re, im, loc); },
        .convert = [](Parser& p, Expr* e, Type* t) { return P::of(p).ftlx_to_complex(e, t); },
        .function = [](Parser& p, StringView name, const Vec<Expr*>& args) { return P::of(p).ftlx_complex_runtime(name, args); },
    },
};

}
}

FTLC_PLUGIN({.name = "interop", .hooks = &Ftl::interop_hooks})
