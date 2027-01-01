#pragma once
// Function pointers that are addresses, and shared libraries: code of other compilers and FTLC's in one process.
// The table at the end says which function answers which of FTLC's hooks, by the topics of src/plugin/hooks.h.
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
#include "interop/gnu.cpp"
#include "interop/itanium.cpp"
#include "interop/signature.cpp"
#include "interop/stdcxx.cpp"
#include "interop/throw.cpp"
#include "interop/std_macros.cpp"
#include "interop/unit.cpp"
#include "interop/lower.cpp"
#include "interop/elf.cpp"
#include "interop/driver.cpp"
#include "interop/executable.cpp"
#include "interop/link.cpp"

namespace Ftl {
namespace {

using P = PluginParser;

// Which topics are on (src/plugin/hooks.h), by the modes the command line asks for.
void ftlx_topics() {
    Plugin::function_pointers.on = Ftlx::fn_addresses;
    Plugin::shared.on = Ftlx::dynamic_image;
    Plugin::names.on = Plugin::instantiation.on = Plugin::classes.on = Plugin::callables.on = Plugin::exceptions.on = Ftlx::class_tables;
    Plugin::abi.on = Plugin::member_pointers.on = Plugin::float128.on = Ftlx::itanium;
    Plugin::library.on = Plugin::library_exceptions.on = Ftlx::other_std;
}

constexpr Plugin::Hooks interop_hooks = {
    .driver = {
        .on = true,
        .option = ftlx_option,
        .options = [](Options& o, i64 cxx_year) {
            Ftlx::cxx_year = cxx_year;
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
        .tokens = [](LexResult& lx, usize from, bool cxx) {
            P::ftlx_visibility(lx, from);
            if (Ftlx::other_std && cxx) P::ftlx_other_std(lx, from);
        },
        .attribute = [](const LexResult& lx, StringView name, usize at) -> u32 {
            return Ftlx::itanium && (name == "abi_tag" || name == "__abi_tag__") ? P::ftlx_abi_tag(lx, at) : 0;
        },
        .attributed = [](Parser& p, const Func* f, const StructDef* sd, u32 ns, u32 v) {
            P::State& s = P::of(p).ext();
            (f ? s.fn_tags_[f] : sd ? s.class_tags_[sd] : s.ns_tags_[ns]) = v - 1;
        },
    },
    .whole = {
        .on = true,
        .finish = [](Parser& p) { return P::of(p).ftlx_prepare(); },
        .finished = [](Parser& p) {
            if (Ftlx::class_tables) P::of(p).ftlx_finish();
        },
        .start_code = [](Parser& p) {
            if (Ftlx::class_tables) P::of(p).ftlx_init_once();
        },
        .globals = IR::ftlx_data,
        .functions = IR::ftlx_entries,
        .link = Backend::PluginExecutable::link,
        .code = Backend::PluginExecutable::code,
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
        .address = [](IR::Lowerer& l, i64 id, const Type* t) { return static_cast<IR::PluginLowerer&>(l).ftlx_function_addr(id, t); },
        .constant_load = IR::ftlx_address_load,
        .position = [](const IR::Module& m, i64 id) -> i64 {
            const IR::Function* f = id < 0 ? nullptr : ext(m).fns[usize(id - Ftlx::first_fn)];
            return f ? f->text_pos : -1;
        },
    },
    .shared = {
        .declared = [](Parser& p, Var* v, u32 ns, bool is_inline, bool local) {
            local ? P::of(p).ftlx_note_extern(v, ns) : P::of(p).ftlx_note_global(v, is_inline);
        },
        .elsewhere = [](Parser& p, const Func* f, StringView n) { return P::of(p).ftlx_not_c_library(f, n); },
        .address = [](IR::Lowerer& l, i64 id) { return static_cast<IR::PluginLowerer&>(l).ftlx_outside_addr(id); },
        .live = Backend::ftlx_mark,
        .thread_local_call = [](Backend::FuncGen& g, const IR::Inst* i) { return static_cast<Backend::PluginFuncGen&>(g).ftlx_tls_call(i); },
        .stays_call = [](const Backend::FuncGen& g, const IR::Inst* i) { return static_cast<const Backend::PluginFuncGen&>(g).ftlx_tls_address(i); },
    },
    .objects = {
        .write = Backend::PluginExecutable::object,
    },
    .object_link = {
        .on = true,
        .files = [](Options& o, const std::function<int(const char*, const std::function<int()>&)>& forked, int& status) {
            return ftlx_has_objects(o) && (status = ftlx_link_objects(o, forked), true);
        },
    },
    .names = {
        .type = [](Parser& p, const Type* t, StructDef* owner, u32 name, bool alias) {
            alias ? P::of(p).ftlx_note_typedef(t, name) : P::of(p).ftlx_note_enum(t, owner, name);
        },
        .inline_member = [](Parser& p, const Func* f) { P::of(p).ftlx_note_inline(f, true); },
        .static_member = [](Parser& p, const Var* v, StructDef* of, u32 name) { P::of(p).ftlx_note_member(v, of, name); },
        .function_instance = [](Parser& p, const Func* f, TemplateDef* td, const Vec<TArg>& args) { P::of(p).ftlx_note_instance(f, nullptr, td, args); },
        .variable_instance = [](Parser& p, const Var* v, TemplateDef* td, const Vec<TArg>& args) { P::of(p).ftlx_note_instance(nullptr, v, td, args); },
        .constant_instance = [](Parser& p, TemplateDef* td, const Vec<TArg>& args) { P::of(p).ftlx_note_instance(nullptr, nullptr, td, args); },
        .constant_object = [](Parser& p, const Var* v) { P::of(p).ftlx_note_instance(nullptr, v, nullptr, {}); },
        .specialized = [](Parser& p, Type* cls, Func* f, Var* v, usize from, bool is_inline) {
            if (v) return P::of(p).ftlx_note_special(cls, v, from);
            if (!cls) from ? P::of(p).ftlx_note_special(f, from) : P::of(p).ftlx_note_special(f, is_inline);
            for (const Type* c = cls; c && c->is_struct(); c = c->sd->outer)
                if (c->sd->tmpl) P::of(p).ftlx_note_special(f, from);
            return false;
        },
        .late_value = [](Parser& p, const Var* v) { P::of(p).ext().late_members_.insert(v); },
        .type_info = [](Parser& p, Var* g, Type* t) { P::of(p).ext().typeids_[g] = t; },
    },
    .instantiation = {
        .declaration = [](Parser& p, usize at) { return P::of(p).ftlx_instantiate_member(at); },
        .function = [](Parser& p, Type* cls, u32 name, Type* fty) {
            if (!Plugin::instantiation.reading) return false;
            cls ? P::of(p).ftlx_instantiate(cls, name, fty) : P::of(p).ftlx_instantiate(name);
            return true;
        },
        .instance = [](Parser& p, TemplateDef* m, const Vec<TArg>& args) { return Plugin::instantiation.reading && P::of(p).ftlx_instantiate(m, args); },
        .specialization = [](Parser& p, TemplateDef* m, const Vec<TArg>& args) { P::of(p).ftlx_define_special(m, args); },
        .asked = [](Parser& p, Func* f) { P::of(p).ftlx_instantiated(f); },
        .asked_member = [](Parser& p, Func* f) { return P::of(p).ftlx_instantiates(f); },
    },
    .classes = {
        .store = [](Parser& p, Type* cls, Expr* obj) { return P::of(p).ftlx_store_words(cls, obj); },
        .place = [](Parser& p, Type* from, Var* v, SrcLoc loc) { return P::of(p).ftlx_place(from, v, loc); },
        .finish = [](Parser& p) { P::of(p).ftlx_finish_polymorphism(); },
    },
    .callables = {
        .value = [](Parser& p, Type* cls, Type* fty, i64 number) { return P::of(p).ftlx_callable(cls, fty, number); },
        .entry = [](Parser& p, Func* d, Stmt* body, usize entry) { P::of(p).ftlx_callable_entry(d, body, entry); },
    },
    .exceptions = {
        .alloc = [](Parser& p, Var* v, Type* t, SrcLoc loc) { return P::of(p).ext().marking_ ? nullptr : P::of(p).ftlx_exc_alloc(v, t, loc); },
        .number = [](Parser& p, int id) { return P::of(p).ftlx_exc_number(id); },
        .may_raise = [](Parser& p, const Func* f) { return P::ftlx_may_raise(f) && f != P::of(p).ext().aside_; },
        .current = [](Parser& p) { P::of(p).ftlx_exc_current(); },
        .finish = [](Parser& p) { P::of(p).ftlx_exc_finish(); },
    },
    .abi = {
        .place_virtual_bases = [](Parser& p, Type* t, u32& align, u32 as, u32 empties) { return P::of(p).ftlx_gnu_vbases(t, align, as, empties); },
        .primary_base = [](Parser& p, Type* t) { return P::of(p).ftlx_primary(t).first; },
        .new_slot = [](Parser& p, Func* m, Func* v) { return P::of(p).ftlx_gnu_moves(m, v); },
        .virtual_base = [](Parser& p, Expr* obj, const VBase& v) { return P::of(p).ftlx_gnu_vbase(obj, v); },
        .pass_tables = [](Parser& p, Type* base, Expr* arg) { return P::of(p).ftlx_gnu_pass(base, arg); },
        .enter_tables = [](Parser& p, Type* cls, Expr* self, Var* sub) { return P::of(p).ftlx_gnu_enter(cls, self, sub); },
        .part = [](Parser& p, const Var* v, Expr* obj) { P::of(p).ext().parts_[v] = obj; },
        .adjusted_this = [](Parser& p, Var* v, SrcLoc loc) { return P::of(p).ftlx_gnu_adjusted(v, loc); },
        .caught_base = [](Parser& p, Var* v, Var* code, SrcLoc loc) { return P::of(p).ftlx_gnu_caught(v, code, loc); },
        .type_id = [](Parser& p, Type* t, Type* as, SrcLoc loc) { return P::of(p).ftlx_gnu_typeid(t, as, loc); },
        .delete_object = [](Parser& p, Type* t, Var* v, Expr* usual, SrcLoc loc) { return P::of(p).ftlx_gnu_delete(t, v, usual, loc); },
        .static_guard = [](Parser& p, u32 name, Var* v, Var* guard, Expr* init, Expr* done, SrcLoc loc) {
            return P::of(p).ftlx_gnu_static(name, v, guard, init, done, loc);
        },
        .labelled = [](Parser& p, const Func* f, u32 label) { P::of(p).ext().labels_[f] = label; },
    },
    .member_pointers = {
        .inside = [](Parser& p, Type* t) { return P::of(p).ftlx_gnu_has_member(t); },
        .nulls = [](Parser& p, Expr* obj) { return P::of(p).ftlx_gnu_nulls(obj); },
        .put = [](Parser& p, Var* in, u32 offset, const Expr* e) { P::of(p).ftlx_gnu_member_data(in, offset, e); },
        .call = [](Parser& p, Expr* bound, Type* t) { P::of(p).ftlx_gnu_member_call(bound, t); },
        .cast = [](Parser& p, Expr* e, Type* to, i64 delta) { return P::of(p).ftlx_gnu_member_cast(e, to, delta); },
        .load = [](IR::Lowerer& l, const Type* t, IR::Inst* a, u8 tb, bool vol) { return static_cast<IR::PluginLowerer&>(l).ftlx_load_gnu(t, a, tb, vol); },
        .store = [](IR::Lowerer& l, const Type* t, IR::Inst* a, IR::Inst* v, u8 tb, bool vol) {
            static_cast<IR::PluginLowerer&>(l).ftlx_store_gnu(t, a, v, tb, vol);
        },
        .set_null = [](IR::Lowerer& l, IR::Inst* a, const Type* t) { static_cast<IR::PluginLowerer&>(l).ftlx_null_members(a, t); },
    },
    .exact_words = {
        .lost = [](Parser&) { Ftlx::inexact = true; },
        .decltype_ = [](Parser& p) { return P::of(p).ftlx_note_decltype(); },
        .array_size = [](Parser& p, i64& n) { return P::of(p).ftlx_note_size(n); },
        .argument = [](Parser& p, Vec<TArg>& args, bool type_param) { return P::of(p).ftlx_note_value(args, type_param); },
        .auto_ = [](Parser& p, const Type* t, u8 cv, bool decltype_auto) { return P::of(p).ftlx_note_auto(t, cv, decltype_auto); },
        .constraints = [](Parser& p, TemplateDef* td) { P::of(p).ftlx_note_constraints(td); },
    },
    .library = {
        .opened = [](Parser&, u32 name, u32 ns) {
            if (name == Plugin::library.std_symbol) Plugin::library.std_ns = ns;
        },
        .unit = ftlx_std_unit,
        .predefined = ftlx_gnu_macros,
        .builtin_function = [](Parser& p, StringView name, SrcLoc loc) { return P::of(p).ftlx_builtin_function(name, loc); },
        .owns = [](const Parser& p, const Entry* e) { return static_cast<const P&>(p).ftlx_own_library(e); },
        .beside = [](Parser& p, Func* f, const Entry& was) { return P::of(p).ftlx_beside_library(f, was); },
        .coroutine_handle = [](Parser& p, SrcLoc loc) { return P::of(p).ftlx_std_handle(loc); },
        .ordering_kind = [](const Parser& p, const Type* t) { return static_cast<const P&>(p).ftlx_ordering_kind(t); },
        .ordering_in = [](Parser& p, Expr* e) { return P::of(p).ftlx_ordering_in(e); },
        .ordering_out = [](Parser& p, Expr* e, Type* as) { return P::of(p).ftlx_ordering_out(e, as); },
    },
    .library_exceptions = {
        .thrown = [](Parser& p, Var* v, Type* t, SrcLoc loc) { return P::of(p).ftlx_gnu_thrown(v, t, loc); },
        .rethrow = [](Parser& p, SrcLoc loc) { return P::of(p).ftlx_gnu_rethrow(loc); },
        .begin_catch = [](Parser& p, SrcLoc loc) { return P::of(p).ftlx_gnu_begin_catch(loc); },
        .caught = [](Parser& p, Type* base, SrcLoc loc) { return P::of(p).ftlx_gnu_caught_object(base, loc); },
        .end_catch = [](Parser& p, SrcLoc loc) { return P::of(p).ftlx_gnu_end_catch(loc); },
        .hold = [](Parser& p, Expr* obj, SrcLoc loc) { return P::of(p).ftlx_gnu_count(obj, true, loc); },
        .release = [](Parser& p, Expr* obj, SrcLoc loc) { return P::of(p).ftlx_gnu_count(obj, false, loc); },
        .held = [](Parser& p, Expr* obj, SrcLoc loc) { return P::of(p).ftlx_gnu_held(obj, loc); },
        .rethrow_held = [](Parser& p, Expr* held, Type* t, SrcLoc loc) { return P::of(p).ftlx_gnu_rethrow_held(held, t, loc); },
        .bad_typeid = [](Parser& p, SrcLoc loc) { return P::of(p).ftlx_gnu_bad_typeid(loc); },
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
    .float128 = {
        .type = [](Parser& p) { return P::of(p).ftlx_float128(); },
        .retyped = [](Parser& p, Expr* e, Type* t) { return P::of(p).ftlx_as(e, t); },
    },
};

}
}

FTLC_PLUGIN({.name = "interop", .hooks = &Ftl::interop_hooks})
