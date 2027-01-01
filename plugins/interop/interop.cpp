#pragma once
// Function pointers that are addresses, so that code of other compilers and FTLC's can call each other.
// The table at the end is where FTLC calls it (src/plugin/hooks.h).
#include "interop/interop.h"
#include "interop/parser.h"
#include "interop/names.cpp"
#include "interop/fnptr.cpp"
#include "interop/lower.cpp"
#include "interop/driver.cpp"

namespace Ftl {
namespace {

using P = PluginParser;

constexpr Plugin::Hooks interop_hooks = {
    .option = ftlx_option,
    .flags = ftlx_flags,
    .put_function = [](Parser& p, Var* in, u32 offset, i64 id) { P::of(p).ftlx_put_fn(in, offset, id); },
    .function_var = [](Parser& p, i64 id) { return P::of(p).ftlx_fn_var(id); },
    .function_of = [](const Program& p, const Var* v) -> i64 {
        const auto& vars = ext(p).fn_vars;
        const auto f = v ? vars.find(v) : vars.end();
        return f == vars.end() ? 0 : Ftlx::first_fn + i64(f->second);
    },
    .call_variadic = [](Parser& p, Expr* fp, Type* fty, Vec<Expr*>& args, SrcLoc loc) { return P::of(p).ftlx_call_variadic(fp, fty, args, loc); },
    .next_argument = [](Parser& p, Expr* ap, Type* t, i64 step, SrcLoc loc) { return P::of(p).ftlx_va_next(ap, t, step, loc); },
    .dispatcher = [](Parser& p, Func* d, Type* fty, const String& key, bool open, const UnorderedMap<Func*, Vec<Type*>>& via_base) {
        return P::of(p).ftlx_dispatch(d, fty, key, open, via_base);
    },
    .finish = [](Parser& p) { return P::of(p).ftlx_prepare(); },
    .globals = IR::ftlx_data,
    .functions = IR::ftlx_entries,
    .function_addr = [](IR::Lowerer& l, i64 id, const Type*) { return static_cast<IR::PluginLowerer&>(l).ftlx_function_addr(id); },
    .constant_load = IR::ftlx_address_load,
    .function_at = [](const IR::Module& m, i64 id) -> i64 {
        const IR::Function* f = id < 0 ? nullptr : ext(m).fns[usize(id - Ftlx::first_fn)];
        return f ? f->text_pos : -1;
    },
};

}
}

FTLC_PLUGIN({.name = "interop", .hooks = &Ftl::interop_hooks})
