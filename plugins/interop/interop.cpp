#pragma once
// Function pointers that are addresses, and shared libraries: code of other compilers and FTLC's in one process.
// The table at the end says which function answers which of FTLC's hooks, by the topics of src/plugin/hooks.h.
//
// A directory for each topic of src/plugin/hooks.h, as far as it needs more than a line in that table:
//   interop.h                                The modes of the command line, and data shared by the stages of FTLC.
//   parser.h                                 The plugin's functions on FTLC's parser, and what it knows of a program.
//   driver/driver.cpp                        The options, and which files and libraries the program is linked with.
//   function_pointers/function_pointers.cpp  Calls through addresses, and functions that other code can call.
//   function_pointers/windows.cpp            Calls as Windows has them.
//   function_pointers/static_data.cpp        Functions' addresses in static data, and the runtime's functions by name.
//   function_pointers/blocks.cpp             The types of Apple's blocks.
//   shared/declared.cpp                      Notes the global variables that other files may share.
//   shared/imports_exports.cpp               What a module imports and exports.
//   shared/lower.cpp                         Where the code finds functions and variables of other files.
//   shared/elf.cpp                           Writes what the system's loader needs: symbols, relocations, segments.
//   shared/macho.cpp                         The same for macOS: FTLC's writer writes it.
//   shared/pe.cpp                            The same for Windows, and a DLL's entry function.
//   shared/declspec.cpp                      __declspec and Microsoft's other words.
//   shared/dll.cpp                           Reads Windows' DLLs.
//   shared/libraries.cpp                     Reads shared libraries and linker scripts.
//   shared/apple.cpp                         macOS or iOS, and where Apple's SDK is.
//   shared/dylib.cpp                         Reads macOS's libraries.
//   shared/public_names.inc                  The names of FTLC's C runtime that a program offers to its libraries.
//   calls/system.cpp                         The system's C library (--libc=system), or none (-nostdlib).
//   calls/headers.cpp                        Its headers: a function they declare is the system's.
//   calls/microsoft_headers.cpp              What is read in place of two of Microsoft's.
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
//   abi/type_info.cpp                        type_info, typeid and dynamic_cast as g++ has them.
//   abi/tables.cpp                           g++'s tables of classes: virtual bases, thunks, VTTs, places in an object.
//   abi/symbols.cpp                          g++'s symbols of functions and variables.
//   member_pointers/member_pointers.cpp      Pointers to members in g++'s form.
//   float128/float128.cpp                    __float128 as a type of its own beside _Float128.
//   exact_words/signature.cpp                A function template's declaration word by word, for the symbols.
//   library/std.cpp                          g++'s C++ library in place of FTLC's: namespace std, <=>.
//   library/coroutines.cpp                   g++'s coroutine handles on FTLC's coroutines.
//   library/macros.cpp                       The macros that g++ predefines.
//   library/features.inc                     The values of __cpp_* by standard.
//   library/options.cpp                      Where g++'s headers and libraries are.
//   library_exceptions/throw.cpp             Exceptions that are g++'s own objects, through frames of both compilers.
//   library_exceptions/frames_x64.cpp        Their machine code.
//   library_exceptions/frames_arm64.cpp
//   objects/object.h                         The encoding of .o files with machine code.
//   objects/object.cpp                       What of a module belongs in its .o file.
//   objects/elf.cpp                          Writes the .o file.
//   objects/options.cpp                      The option -c -fobject-code.
//   objects/unit.cpp                         What a .o file offers to the others.
//   objects/executable.cpp                   With all machine code made: the .o file, or the link with those of others.
//   object_link/foreign.h                    Reads .o and .a files of other compilers.
//   object_link/macho_object.h               Those of macOS, in the form of Linux's.
//   object_link/foreign.cpp                  Links them: their data and code become parts of the program.
//   object_link/link.cpp                     Links .o files of FTLC's own, or those that have the program's main.
//   object_link/options.cpp                  .o and .a files on the command line.
//   rt/                                      What is added to FTLC's C runtime.

#include "interop/interop.h"
#include "interop/parser.h"
#include "interop/shared/declared.cpp"
#include "interop/shared/declspec.cpp"
#include "interop/function_pointers/static_data.cpp"
#include "interop/names/names.cpp"
#include "interop/instantiation/templates.cpp"
#if defined(FTL_ARCH_A64)
#include "interop/function_pointers/arm64.cpp"
#else
#include "interop/function_pointers/x64.cpp"
#endif
#include "interop/function_pointers/function_pointers.cpp"
#include "interop/function_pointers/blocks.cpp"
#include "interop/shared/imports_exports.cpp"
#include "interop/calls/system.cpp"
#include "interop/calls/headers.cpp"
#include "interop/calls/microsoft_headers.cpp"
#include "interop/calls/own.cpp"
#include "interop/calls/stdio.cpp"
#include "interop/complex_types/complex.cpp"
#include "interop/names/definitions.cpp"
#include "interop/classes/tables.cpp"
#include "interop/exceptions/exceptions.cpp"
#include "interop/callables/callables.cpp"
#include "interop/classes/finish.cpp"
#include "interop/abi/type_info.cpp"
#include "interop/member_pointers/member_pointers.cpp"
#include "interop/abi/tables.cpp"
#include "interop/float128/float128.cpp"
#include "interop/abi/symbols.cpp"
#include "interop/exact_words/signature.cpp"
#include "interop/library/std.cpp"
#if defined(FTL_ARCH_A64)
#include "interop/library_exceptions/frames_arm64.cpp"
#else
#include "interop/library_exceptions/frames_x64.cpp"
#endif
#include "interop/library_exceptions/throw.cpp"
#include "interop/library/coroutines.cpp"
#include "interop/library/macros.cpp"
#include "interop/objects/unit.cpp"
#include "interop/shared/lower.cpp"
#include "interop/shared/elf.cpp"
#include "interop/shared/macho.cpp"
#include "interop/shared/pe.cpp"
#include "interop/driver/driver.cpp"
#include "interop/objects/executable.cpp"
#include "interop/object_link/link.cpp"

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
    Plugin::abi.on = Plugin::member_pointers.on = Plugin::float128.on = Ftlx::itanium;
    Plugin::abi.cookie_start = Plugin::abi.cxx11_pod = Ftlx::itanium && Ftlx::apple;
    Plugin::library_exceptions.on = Ftlx::other_std;
    Plugin::library.on = Ftlx::other_std || Ftlx::dyn.system;
    Plugin::library.c_only = !Ftlx::other_std;
    Plugin::library.new_outside = Ftlx::other_std;
}

constexpr Plugin::Hooks interop_hooks = {
    .driver = {
        .on = true,
        .option = interop_option,
        .options = [](Options& o, i64 cxx_year) {
            Ftlx::cxx_year = cxx_year;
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
            if (Ftlx::windows) microsoft_words(lx, from, cxx);
            P::visibility(lx, from, cxx);
            one_c_library(lx);
            if (Ftlx::other_std && cxx) P::rename_std(lx, from);
            if (Ftlx::apple && Ftlx::dyn.system) P::blocks(lx, from);
        },
        .number = [](StringView n) { return Ftlx::windows ? microsoft_number(n) : String(); },
        .attribute = [](const LexResult& lx, StringView name, usize at) -> u32 {
            return Ftlx::itanium && (name == "abi_tag" || name == "__abi_tag__") ? P::abi_tag(lx, at) : 0;
        },
        .attributed = [](Parser& p, const Func* f, const StructDef* sd, u32 ns, u32 v) {
            P::State& s = P::of(p).ext();
            (f ? s.fn_tags_[f] : sd ? s.class_tags_[sd] : s.ns_tags_[ns]) = v - 1;
        },
        .pointer = [](Parser& p, Type* to) { return P::of(p).block_pointer(to); },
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
        .link = Backend::PluginExecutable::link,
        .code = Backend::PluginExecutable::code,
        .image = Backend::dynamic_segment,
    },
    .calls = {
        .target = [](Parser& p, Func* f, SrcLoc loc) {
            if (!Ftlx::dyn.system || !f->c_runtime || f->cls || P::of(p).in_runtime()
                || !(Ftlx::arm64 || P::of(p).x87_ld()))
                return f;
            Func* own = P::of(p).complex_long(f, loc);
            return own ? own : f;
        },
        .make = [](Parser& p, Func* f, Vec<Expr*>& args, SrcLoc loc) { return P::of(p).call_outside(f, args, loc); },
        .builtin = [](Parser& p, StringView name, SrcLoc loc) {
            if (name == "__builtin_ftl_std_handle") return P::of(p).std_handle(loc);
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
        .address = [](IR::Lowerer& l, i64 id, const Type* t) {
            return static_cast<IR::PluginLowerer&>(l).function_addr(id, t);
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
        .thread_local_call = [](Backend::FuncGen& g, const IR::Inst* i) {
            return static_cast<Backend::PluginFuncGen&>(g).tls_call(i);
        },
        .stays_call = [](const Backend::FuncGen& g, const IR::Inst* i) {
            return static_cast<const Backend::PluginFuncGen&>(g).tls_address(i);
        },
        .plan = Backend::mach_plan,
        .section = Backend::mach_section,
        .fill = Backend::mach_fill,
        .fill_pe = Backend::pe_fill,
    },
    .objects = {
        .write = Backend::PluginExecutable::object,
    },
    .object_link = {
        .on = true,
        .files = [](Options& o, const std::function<int(const char*, const std::function<int()>&)>& forked,
                int& status) {
            return has_objects(o) && (status = link_objects(o, forked), true);
        },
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
    .abi = {
        .place_virtual_bases = [](Parser& p, Type* t, u32& align, u32 as, u32 empties) {
            return P::of(p).gnu_vbases(t, align, as, empties);
        },
        .primary_base = [](Parser& p, Type* t) { return P::of(p).primary_class(t).first; },
        .new_slot = [](Parser& p, Func* m, Func* v) { return P::of(p).gnu_moves(m, v); },
        .virtual_base = [](Parser& p, Expr* obj, const VBase& v) { return P::of(p).gnu_vbase(obj, v); },
        .pass_tables = [](Parser& p, Type* base, Expr* arg) { return P::of(p).gnu_pass(base, arg); },
        .enter_tables = [](Parser& p, Type* cls, Expr* self, Var* sub) { return P::of(p).gnu_enter(cls, self, sub); },
        .part = [](Parser& p, const Var* v, Expr* obj) { P::of(p).ext().parts_[v] = obj; },
        .adjusted_this = [](Parser& p, Var* v, SrcLoc loc) { return P::of(p).gnu_adjusted(v, loc); },
        .caught_base = [](Parser& p, Var* v, Var* code, SrcLoc loc) { return P::of(p).gnu_caught(v, code, loc); },
        .type_id = [](Parser& p, Type* t, Type* as, SrcLoc loc) { return P::of(p).gnu_typeid(t, as, loc); },
        .delete_object = [](Parser& p, Type* t, Var* v, Expr* usual, SrcLoc loc) {
            return P::of(p).gnu_delete(t, v, usual, loc);
        },
        .static_guard = [](Parser& p, u32 name, Var* v, Var* guard, Expr* init, Expr* done, SrcLoc loc) {
            return P::of(p).gnu_static(name, v, guard, init, done, loc);
        },
        .labelled = [](Parser& p, const Func* f, u32 label) { P::of(p).ext().labels_[f] = label; },
    },
    .member_pointers = {
        .inside = [](Parser& p, Type* t) { return P::of(p).gnu_has_member(t); },
        .nulls = [](Parser& p, Expr* obj) { return P::of(p).gnu_nulls(obj); },
        .put = [](Parser& p, Var* in, u32 offset, const Expr* e) { P::of(p).gnu_member_data(in, offset, e); },
        .call = [](Parser& p, Expr* bound, Type* t) { P::of(p).gnu_member_call(bound, t); },
        .cast = [](Parser& p, Expr* e, Type* to, i64 delta) { return P::of(p).gnu_member_cast(e, to, delta); },
        .load = [](IR::Lowerer& l, const Type* t, IR::Inst* a, u8 tb, bool vol) {
            return static_cast<IR::PluginLowerer&>(l).load_gnu(t, a, tb, vol);
        },
        .store = [](IR::Lowerer& l, const Type* t, IR::Inst* a, IR::Inst* v, u8 tb, bool vol) {
            static_cast<IR::PluginLowerer&>(l).store_gnu(t, a, v, tb, vol);
        },
        .set_null = [](IR::Lowerer& l, IR::Inst* a, const Type* t) {
            static_cast<IR::PluginLowerer&>(l).null_members(a, t);
        },
    },
    .exact_words = {
        .lost = [](Parser&) { Ftlx::inexact = true; },
        .decltype_ = [](Parser& p) { return P::of(p).note_decltype(); },
        .array_size = [](Parser& p, i64& n) { return P::of(p).note_size(n); },
        .argument = [](Parser& p, Vec<TArg>& args, bool type_param) { return P::of(p).note_value(args, type_param); },
        .auto_ = [](Parser& p, const Type* t, u8 cv, bool decltype_auto) {
            return P::of(p).note_auto(t, cv, decltype_auto);
        },
        .constraints = [](Parser& p, TemplateDef* td) { P::of(p).note_constraints(td); },
    },
    .library = {
        .opened = [](Parser&, u32 name, u32 ns) {
            if (name == Ftlx::std_symbol) Plugin::library.std_ns = ns;
        },
        .unit = std_unit,
        .predefined = gnu_macros,
        .unseen = unseen_macro,
        .header = [](const String& dir, StringView name) { return Ftlx::apple ? framework_header(dir, name) : String(); },
        .text = [](const String& path) { return Ftlx::windows ? microsoft_text(path) : StringView(); },
        .builtin_function = [](Parser& p, StringView name, SrcLoc loc) { return P::of(p).library_builtin(name, loc); },
        .owns = [](const Parser& p, const Entry* e) { return static_cast<const P&>(p).own_library(e); },
        .beside = [](Parser& p, Func* f, const Entry& was) { return P::of(p).beside_library(f, was); },
        .ordering_kind = [](const Parser& p, const Type* t) { return static_cast<const P&>(p).std_ordering_kind(t); },
        .ordering_in = [](Parser& p, Expr* e) { return P::of(p).std_ordering_in(e); },
        .ordering_out = [](Parser& p, Expr* e, Type* as) { return P::of(p).std_ordering_out(e, as); },
    },
    .library_exceptions = {
        .thrown = [](Parser& p, Var* v, Type* t, SrcLoc loc) { return P::of(p).gnu_thrown(v, t, loc); },
        .rethrow = [](Parser& p, SrcLoc loc) { return P::of(p).gnu_rethrow(loc); },
        .begin_catch = [](Parser& p, SrcLoc loc) { return P::of(p).gnu_begin_catch(loc); },
        .caught = [](Parser& p, Type* base, SrcLoc loc) { return P::of(p).gnu_caught_object(base, loc); },
        .end_catch = [](Parser& p, SrcLoc loc) { return P::of(p).gnu_end_catch(loc); },
        .hold = [](Parser& p, Expr* obj, SrcLoc loc) { return P::of(p).gnu_count(obj, true, loc); },
        .release = [](Parser& p, Expr* obj, SrcLoc loc) { return P::of(p).gnu_count(obj, false, loc); },
        .held = [](Parser& p, Expr* obj, SrcLoc loc) { return P::of(p).gnu_held(obj, loc); },
        .rethrow_held = [](Parser& p, Expr* held, Type* t, SrcLoc loc) {
            return P::of(p).gnu_rethrow_held(held, t, loc);
        },
        .bad_typeid = [](Parser& p, SrcLoc loc) { return P::of(p).gnu_bad("__cxa_bad_typeid", loc); },
        .bad_cast = [](Parser& p, SrcLoc loc) { return P::of(p).gnu_bad("__cxa_bad_cast", loc); },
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
    .float128 = {
        .type = [](Parser& p) { return P::of(p).float128_type(); },
        .retyped = [](Parser& p, Expr* e, Type* t) { return P::of(p).with_type(e, t); },
    },
};

}
}

FTLC_PLUGIN({.name = "interop", .hooks = &Ftl::interop_hooks})
