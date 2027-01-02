#pragma once
// Function pointers that are addresses, and shared libraries: code of other compilers and FTLC's in one process.
// The table at the end says which function answers which of FTLC's hooks, by the topics of src/plugin/hooks.h.
//
// A directory for each topic of src/plugin/hooks.h, as far as it needs more than a line in that table:
//   interop.h                                The modes of the command line, and data shared by the stages of FTLC.
//   parser.h                                 The plugin's functions on FTLC's parser, and what it knows of a program.
//   driver/driver.cpp                        The options, and which files and libraries the program is linked with.
//   function_pointers/function_pointers.cpp  Calls through addresses, and functions that other code can call.
//   function_pointers/static_data.cpp        Functions' addresses in static data, and the runtime's functions by name.
//   shared/declared.cpp                      Notes the global variables that other files may share.
//   shared/imports_exports.cpp               What a module imports and exports.
//   shared/lower.cpp                         Where the code finds functions and variables of other files.
//   shared/elf.cpp                           Writes what the system's loader needs: symbols, relocations, segments.
//   shared/libraries.cpp                     Reads shared libraries and linker scripts.
//   shared/public_names.inc                  The names of FTLC's C runtime that a program offers to its libraries.
//   calls/system.cpp                         The system's C library (--libc=system), or none (-nostdlib).
//   calls/headers.cpp                        Its headers: a function they declare is the system's.
//   calls/own.cpp                            Functions that stay FTLC's with the system's C library (--own).
//   calls/stdio.cpp                          printf and the like when stdin, stdout or stderr may be assigned.
//   calls/options.cpp                        The options --libc=system and --own.
//   complex_types/complex.cpp                Complex numbers as the system's C library has them.
//   names/names.cpp                          The names by which files know types, functions and variables of C++.
//   names/definitions.cpp                    What several files define: inline variables, thread-locals, start code.
//   instantiation/templates.cpp              Explicit instantiations and specializations other files count on.
//   classes/tables.cpp                       A table for each class, whose address its objects hold.
//   classes/finish.cpp                       What asked for a class's number reads its table; also in static data.
//   callables/callables.cpp                  std::function across files.
//   exceptions/exceptions.cpp                Exceptions across files: a record for each type that is thrown.
//   rt/                                      What is added to FTLC's C runtime.

#include "interop/interop.h"
#include "interop/parser.h"
#include "interop/shared/declared.cpp"
#include "interop/function_pointers/static_data.cpp"
#include "interop/names/names.cpp"
#include "interop/instantiation/templates.cpp"
#include "interop/function_pointers/function_pointers.cpp"
#include "interop/shared/imports_exports.cpp"
#include "interop/calls/system.cpp"
#include "interop/calls/headers.cpp"
#include "interop/calls/own.cpp"
#include "interop/calls/stdio.cpp"
#include "interop/complex_types/complex.cpp"
#include "interop/names/definitions.cpp"
#include "interop/classes/tables.cpp"
#include "interop/exceptions/exceptions.cpp"
#include "interop/callables/callables.cpp"
#include "interop/classes/finish.cpp"
#include "interop/shared/lower.cpp"
#include "interop/shared/elf.cpp"
#include "interop/driver/driver.cpp"

namespace Ftl {
namespace {

using P = PluginParser;

// Which topics are on (src/plugin/hooks.h), by the modes the command line asks for.
void topics() {
    Plugin::function_pointers.on = Ftlx::fn_addresses;
    Plugin::shared.on = Ftlx::dynamic_image;
    Plugin::calls.on = Ftlx::fn_addresses || Ftlx::dyn.foreign();
    Plugin::names.on = Plugin::instantiation.on = Plugin::classes.on = Plugin::callables.on = Plugin::exceptions.on =
        Ftlx::class_tables;
    Plugin::library.on = Plugin::library.c_only = Ftlx::dyn.system;
}

constexpr Plugin::Hooks interop_hooks = {
    .driver = {
        .on = true,
        .option = interop_option,
        .options = [](Options& o, i64) {
            link_inputs(o);
            topics();
        },
        .flags = [](const LinkFlags& l) {
            check_flags(l);
            topics();
        },
        .key = key_libraries,
    },
    .source = {
        .on = true,
        .tokens = [](LexResult& lx, usize from, bool cxx) {
            P::visibility(lx, from, cxx);
            one_c_library(lx);
        },
    },
    .whole = {
        .on = true,
        .finish = [](Parser& p) { return P::of(p).prepare_module(); },
        .finished = [](Parser& p) {
            if (Ftlx::class_tables) P::of(p).finish_classes();
        },
        .start_code = [](Parser& p) {
            if (Ftlx::class_tables) P::of(p).init_once();
        },
        .globals = IR::module_data,
        .functions = IR::entries,
        .image = Backend::dynamic_segment,
    },
    .calls = {
        .target = [](Parser& p, Func* f, SrcLoc loc) {
            if (!Ftlx::dyn.system || !f->c_runtime || f->cls || P::of(p).in_runtime() || !P::of(p).x87_ld()) return f;
            Func* own = P::of(p).complex_long(f, loc);
            return own ? own : f;
        },
        .make = [](Parser& p, Func* f, Vec<Expr*>& args, SrcLoc loc) { return P::of(p).call_outside(f, args, loc); },
        .builtin = [](Parser& p, StringView name, SrcLoc loc) {
            Expr* e = P::of(p).assigned_print(name, loc);
            return e ? e : P::of(p).long_complex_builtin(name, loc);
        },
        .stdio = [](Parser& p, StringView name, Vec<Expr*>& args, SrcLoc loc, Expr*& made) {
            return P::of(p).stdio_call(name, args, loc, made);
        },
    },
    .function_pointers = {
        .put = [](Parser& p, Var* in, u32 offset, i64 id) { P::of(p).put_fn(in, offset, id); },
        .variable = [](Parser& p, i64 id) { return P::of(p).fn_var(id); },
        .number = [](const Program& p, const Var* v) -> i64 {
            const auto& vars = ext(p).fn_vars;
            const auto f = v ? vars.find(v) : vars.end();
            return f == vars.end() ? 0 : Ftlx::first_fn + i64(f->second);
        },
        .dispatcher = [](Parser& p, Func* d, Type* fty, const String& key, bool open, const UnorderedMap<Func*,
                Vec<Type*>>& via_base) {
            return P::of(p).fill_dispatcher(d, fty, key, open, via_base);
        },
        .call_variadic = [](Parser& p, Expr* fp, Type* fty, Vec<Expr*>& args, SrcLoc loc) {
            return P::of(p).call_variadic_address(fp, fty, args, loc);
        },
        .next_argument = [](Parser& p, Expr* ap, Type* t, i64 step, SrcLoc loc) {
            return P::of(p).va_next(ap, t, step, loc);
        },
        .address = [](IR::Lowerer& l, i64 id, const Type*) {
            return static_cast<IR::PluginLowerer&>(l).function_addr(id);
        },
        .constant_load = IR::address_load,
        .position = [](const IR::Module& m, i64 id) -> i64 {
            const IR::Function* f = id < 0 ? nullptr : ext(m).fns[usize(id - Ftlx::first_fn)];
            return f ? f->text_pos : -1;
        },
    },
    .shared = {
        .declared = [](Parser& p, Var* v, u32 ns, bool is_inline, bool local) {
            local ? P::of(p).note_extern(v, ns) : P::of(p).note_global(v, is_inline);
        },
        .elsewhere = [](Parser& p, const Func* f, StringView n) { return P::of(p).not_c_library(f, n); },
        .thread_object = [](Parser& p, SrcLoc loc) { return P::of(p).thread_object(loc); },
        .address = [](IR::Lowerer& l, i64 id) { return static_cast<IR::PluginLowerer&>(l).outside_addr(id); },
        .live = Backend::mark_kept,
    },
    .names = {
        .type = [](Parser& p, const Type* t, StructDef* owner, u32 name, bool alias) {
            alias ? P::of(p).note_typedef(t, name) : P::of(p).note_enum(t, owner, name);
        },
        .inline_member = [](Parser& p, const Func* f) { P::of(p).note_inline(f, true); },
        .static_member = [](Parser& p, const Var* v, StructDef* of, u32 name) { P::of(p).note_member(v, of, name); },
        .function_instance = [](Parser& p, const Func* f, TemplateDef* td, const Vec<TArg>& args) {
            P::of(p).note_instance(f, nullptr, td, args);
        },
        .variable_instance = [](Parser& p, const Var* v, TemplateDef* td, const Vec<TArg>& args) {
            P::of(p).note_instance(nullptr, v, td, args);
        },
        .constant_instance = [](Parser& p, TemplateDef* td, const Vec<TArg>& args) {
            P::of(p).note_instance(nullptr, nullptr, td, args);
        },
        .constant_object = [](Parser& p, const Var* v) { P::of(p).note_instance(nullptr, v, nullptr, {}); },
        .specialized = [](Parser& p, Type* cls, Func* f, Var* v, usize from, bool is_inline) {
            if (v) return P::of(p).note_special(cls, v, from);
            if (!cls) from ? P::of(p).note_special(f, from) : P::of(p).note_special(f, is_inline);
            for (const Type* c = cls; c && c->is_struct(); c = c->sd->outer)
                if (c->sd->tmpl) P::of(p).note_special(f, from);
            return false;
        },
        .late_value = [](Parser& p, const Var* v) { P::of(p).ext().late_members_.insert(v); },
        .type_info = [](Parser& p, Var* g, Type* t) { P::of(p).ext().typeids_[g] = t; },
    },
    .instantiation = {
        .declaration = [](Parser& p, usize at) { return P::of(p).instantiate_member(at); },
        .function = [](Parser& p, Type* cls, u32 name, Type* fty) {
            if (!Plugin::instantiation.reading) return false;
            cls ? P::of(p).instantiate(cls, name, fty) : P::of(p).instantiate(name);
            return true;
        },
        .instance = [](Parser& p, TemplateDef* m, const Vec<TArg>& args) {
            return Plugin::instantiation.reading && P::of(p).instantiate(m, args);
        },
        .specialization = [](Parser& p, TemplateDef* m, const Vec<TArg>& args) { P::of(p).define_special(m, args); },
        .asked = [](Parser& p, Func* f) { P::of(p).instantiated(f); },
        .asked_member = [](Parser& p, Func* f) { return P::of(p).instantiates(f); },
    },
    .classes = {
        .store = [](Parser& p, Type* cls, Expr* obj) { return P::of(p).store_words(cls, obj); },
        .place = [](Parser& p, Type* from, Var* v, SrcLoc loc) { return P::of(p).whole_object(from, v, loc); },
        .finish = [](Parser& p) { P::of(p).finish_tables(); },
    },
    .callables = {
        .value = [](Parser& p, Type* cls, Type* fty, i64 number) { return P::of(p).callable(cls, fty, number); },
        .entry = [](Parser& p, Func* d, Stmt* body, usize entry) { P::of(p).callable_entry(d, body, entry); },
    },
    .exceptions = {
        .alloc = [](Parser& p, Var* v, Type* t, SrcLoc loc) {
            return P::of(p).ext().marking_ ? nullptr : P::of(p).alloc_exception(v, t, loc);
        },
        .number = [](Parser& p, int id) { return P::of(p).exception_number(id); },
        .may_raise = [](Parser& p, const Func* f) { return P::can_raise(f) && f != P::of(p).ext().aside_; },
        .current = [](Parser& p) { P::of(p).exc_current(); },
        .finish = [](Parser& p) { P::of(p).exc_finish(); },
    },
    .library = {
        .unit = [](bool cxx, bool, Vec<String>*, String& macros) { system_unit(cxx, macros); },
        .predefined = [](Preprocessor&) {},
        .unseen = unseen_macro,
        .builtin_function = [](Parser&, StringView, SrcLoc) -> Func* { return nullptr; },
        .owns = [](const Parser& p, const Entry* e) { return static_cast<const P&>(p).system_declares(e) > 0; },
        .beside = [](Parser& p, Func* f, const Entry& was) { return P::of(p).beside_builtin(f, was); },
        .ordering_kind = [](const Parser& p, const Type* t) { return p.ordering_kind(t); },
        .ordering_in = [](Parser&, Expr* e) { return e; },
        .ordering_out = [](Parser&, Expr* e, Type*) { return e; },
    },
    .complex_types = {
        .on = true,
        .is = [](const Type* t) { return complex(t) != ComplexKind::No; },
        .type = [](Parser& p, Type* part) -> Type* {
            const char* name = P::of(p).cplx_name(part);
            return name ? P::of(p).runtime_tag(name) : nullptr;
        },
        .make = [](Parser& p, Type* t, Expr* re, Expr* im, SrcLoc loc) {
            return P::of(p).complex_make(t, re, im, loc);
        },
        .convert = [](Parser& p, Expr* e, Type* t) { return P::of(p).to_complex(e, t); },
        .function = [](Parser& p, StringView name, const Vec<Expr*>& args) {
            return P::of(p).complex_runtime(name, args);
        },
    },
};

}
}

FTLC_PLUGIN({.name = "interop", .hooks = &Ftl::interop_hooks})
