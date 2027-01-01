// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

// What a plugin can change in the compiler itself. A plugin sets Plugin::hooks to a table of these functions; those it leaves out do
// nothing. Only a build with plugins has any of this: the places that call them are inside FTLC_HOOK(...).
#pragma once
#ifndef FTLC_PLUGINS
#define FTLC_HOOK(...)
#else
#define FTLC_HOOK(...) __VA_ARGS__
#include "support/common.h"
#include <functional>
#include <memory>

namespace {
struct Options;
struct LinkFlags;
}

namespace Ftl {
struct Expr;
struct Func;
struct Hasher;
struct LexResult;
struct Program;
struct SrcLoc;
struct Stmt;
struct StructDef;
struct TArg;
struct TemplateDef;
struct VBase;
struct Type;
struct Var;
namespace {
class Parser;
struct Entry;
struct Preprocessor;
}
namespace Backend {
class Executable;
struct LinkImage;
namespace {
class FuncGen;
}
}
namespace IR {
struct Function;
struct Inst;
struct Module;
namespace {
class Lowerer;
}
}
}

namespace Ftl::Plugin {

// An executable that has been laid out but not written.
struct Image {
    Vec<u8>&head, &tail;
    usize tail_off, data_off;
    u64 image_base;
    usize text_off;
    const Vec<u64>& at;
    const Vec<u8>& live;
    u64 tls_start, tls_size, tls_init;
    u32 tls_align;
    u64 data_addr, end, align;
};

// The one function that a call in a class table goes to: impl, for the part at 'at' of a c; impl's own part is at 'to'.
struct Overrider {
    Ftl::Type* c;
    Func* impl;
    u32 at, to;
};

struct Hooks {
    // The command line: an option of the plugin's (argv[i]; it may take what follows), all options read, the code's
    // flags, what the build cache goes by.
    bool (*option)(Options&, int argc, char** argv, int& i) = [](Options&, int, char**, int&) { return false; };
    void (*options)(Options&) = [](Options&) {};
    void (*flags)(const LinkFlags&) = [](const LinkFlags&) {};
    void (*key)(Hasher&) = [](Hasher&) {};

    // The program's text, before attributes are taken out; an attribute FTLC doesn't know, at a token: what the plugin
    // makes of it, or 0; and what has it.
    void (*tokens)(LexResult&, usize from, bool cxx) = [](LexResult&, usize, bool) {};
    u32 (*attribute)(const LexResult&, StringView name, usize at) =
        [](const LexResult&, StringView, usize) -> u32 { return 0; };
    void (*attributed)(Parser&, const Func*, const StructDef*, u32 ns, u32 value) = nullptr;
    // dynamic_image: a global variable was declared, in namespace ns; local: by an extern in a function.
    void (*declared)(Parser&, Var*, u32 ns, bool is_inline, bool local) = [](Parser&, Var*, u32, bool, bool) {};
    // dynamic_image: a function the program only declares isn't the C library's of that name.
    bool (*elsewhere)(Parser&, const Func*, StringView name) = [](Parser&, const Func*, StringView) { return false; };
    // fn_addresses: static data holds the address of function number id; the variable that stands for it in
    // relocations; and its number, or 0.
    void (*put_function)(Parser&, Var* in, u32 offset, i64 id) = nullptr;
    Var* (*function_var)(Parser&, i64 id) = nullptr;
    i64 (*function_of)(const Ftl::Program&, const Var*) = nullptr;
    // A call of f to make in another way, or null.
    Expr* (*call)(Parser&, Func* f, Vec<Expr*>& args, SrcLoc) =
        [](Parser&, Func*, Vec<Expr*>&, SrcLoc) -> Expr* { return nullptr; };
    // The function to call when f is; a name the plugin builds in; printf, scanf and fprintf: true if the plugin
    // decides (null: an ordinary call).
    Func* (*callee)(Parser&, Func* f, SrcLoc) = [](Parser&, Func* f, SrcLoc) { return f; };
    Expr* (*builtin)(Parser&, StringView name, SrcLoc) = [](Parser&, StringView, SrcLoc) -> Expr* { return nullptr; };
    bool (*stdio)(Parser&, StringView name, Vec<Expr*>& args, SrcLoc, Expr*& made) =
        [](Parser&, StringView, Vec<Expr*>&, SrcLoc, Expr*&) { return false; };
    // More complex types: whether t is one, the one of two parts, a value of two parts, a conversion to or from one,
    // the runtime's function for them.
    bool (*complex)(const Ftl::Type* t) = [](const Ftl::Type*) { return false; };
    Ftl::Type* (*complex_type)(Parser&, Ftl::Type* part) = [](Parser&, Ftl::Type*) -> Ftl::Type* { return nullptr; };
    Expr* (*complex_make)(Parser&, Ftl::Type* t, Expr* re, Expr* im, SrcLoc) =
        [](Parser&, Ftl::Type*, Expr*, Expr*, SrcLoc) -> Expr* { return nullptr; };
    Expr* (*to_complex)(Parser&, Expr*, Ftl::Type* t) = [](Parser&, Expr*, Ftl::Type*) -> Expr* { return nullptr; };
    StringView (*complex_function)(Parser&, StringView name, const Vec<Expr*>& args) =
        [](Parser&, StringView name, const Vec<Expr*>&) { return name; };
    // fn_addresses: a variadic call through a pointer; where va_arg finds the next argument; the function that calls
    // through pointers of a type.
    Expr* (*call_variadic)(Parser&, Expr* fp, Ftl::Type* fty, Vec<Expr*>& args, SrcLoc) = nullptr;
    Expr* (*next_argument)(Parser&, Expr* ap, Ftl::Type* t, i64 step, SrcLoc) = nullptr;
    bool (*dispatcher)(Parser&, Func* d, Ftl::Type* fty, const String& key, bool open, const UnorderedMap<Func*, Vec<Ftl::Type*>>& via_base) = nullptr;
    // class_tables: what a name in another file has to say. An enum or its typedef; a member (a function: it is
    // inline); an instance of a template (neither f nor v: of the constant that is asked for next, a v without td: that
    // is v); an explicit specialization, declared from a token on or inline or not (true: only a declaration); a
    // variable with its value outside its class or first declaration; the type_info g is of.
    void (*named)(Parser&, const Ftl::Type*, StructDef* owner, u32 name, bool alias) = nullptr;
    void (*member)(Parser&, const Func* f, const Var* v, StructDef* of, u32 name) = nullptr;
    void (*instance)(Parser&, const Func* f, const Var* v, TemplateDef* td, const Vec<TArg>& args) = nullptr;
    bool (*specialized)(Parser&, Ftl::Type* cls, Func* f, Var* v, usize from, bool is_inline) = nullptr;
    void (*late_value)(Parser&, const Var*) = nullptr;
    void (*type_info)(Parser&, Var* g, Ftl::Type* t) = nullptr;
    // class_tables: explicit instantiation. What follows 'template' at a token, for what FTLC doesn't do itself;
    // whether that is being read; then the function it names (in cls, or null), and the instance of a template (made
    // only if 'explicitly', else for a specialization with a body); an instance was asked for (member: as part of its
    // class; false: not to be made).
    bool (*instantiate)(Parser&, usize at) = nullptr;
    bool (*instantiate_function)(Parser&, Ftl::Type* cls, u32 name, Ftl::Type* fty) = nullptr;
    bool (*instantiate_template)(Parser&, TemplateDef*, const Vec<TArg>& args, bool explicitly) = nullptr;
    bool (*instantiated)(Parser&, Func*, bool member) = nullptr;
    // class_tables: writes the table's address into an object; where the whole object begins, seen from the word in p;
    // the tables themselves.
    Expr* (*store_class)(Parser&, Ftl::Type* cls, Expr* obj) = nullptr;
    Expr* (*class_place)(Parser&, Ftl::Type* from, Var* p, SrcLoc) = nullptr;
    void (*finish_classes)(Parser&) = nullptr;
    // class_tables: exceptions. The memory for one of type t (null: as usual), its type's number,
    // std::current_exception's and the like, what is thrown from outside, whether f may set the flag; std::function:
    // what stands for a callable, and the code that calls or copies one by it.
    Expr* (*exc_alloc)(Parser&, Var* p, Ftl::Type* t, SrcLoc) = nullptr;
    int (*exc_number)(Parser&, int id) = nullptr;
    void (*exc_current)(Parser&) = nullptr;
    void (*exc_finish)(Parser&) = nullptr;
    bool (*may_raise)(Parser&, const Func*) = nullptr;
    Expr* (*callable)(Parser&, Ftl::Type* cls, Ftl::Type* fty, i64 number) = nullptr;
    void (*callable_entry)(Parser&, Func* d, Stmt* body, usize entry) = nullptr;
    // itanium: the layout of a class. Its virtual bases (the size so far, and the alignment, may change); the base
    // whose table it shares; whether m gets another slot than v, which it overrides; where a virtual base is; the parts
    // of an object that is being made or destroyed find their tables (pass: before the call for a part, enter: at the
    // start of a constructor or destructor; part: the object a pointer was made from).
    u32 (*place_virtual_bases)(Parser&, Ftl::Type* cls, u32& align, u32 align_as, u32 empties) = nullptr;
    Ftl::Type* (*primary_base)(Parser&, Ftl::Type* cls) = nullptr;
    bool (*new_slot)(Parser&, Func* m, Func* v) = nullptr;
    Expr* (*virtual_base)(Parser&, Expr* obj, const VBase&) = nullptr;
    Expr* (*pass_tables)(Parser&, Ftl::Type* base, Expr* arg) = nullptr;
    Expr* (*enter_tables)(Parser&, Ftl::Type* cls, Expr* self, Var* sub) = nullptr;
    void (*part)(Parser&, const Var*, Expr* obj) = nullptr;
    // itanium: 'this' as an overrider wants it, typeid, delete, a caught class's base, the guard of a static variable,
    // a function with asm("name").
    Expr* (*adjusted_this)(Parser&, Var* p, SrcLoc) = nullptr;
    Expr* (*type_id)(Parser&, Ftl::Type* t, Ftl::Type* as, SrcLoc) = nullptr;
    Expr* (*delete_object)(Parser&, Ftl::Type* t, Var* p, Expr* usual, SrcLoc) = nullptr;
    Expr* (*caught_base)(Parser&, Var* p, Var* code, SrcLoc) = nullptr;
    Expr* (*static_guard)(Parser&, u32 name, Var*, Var* guard, Expr* init, Expr* done, SrcLoc) = nullptr;
    void (*labelled)(Parser&, const Func*, u32 label) = nullptr;
    // itanium: pointers to members have g++'s form in memory: whether t has one of data (null isn't 0), code that sets
    // those in obj to null, one of a function in static data, a call through one, a conversion to another class; and
    // loads and stores of them.
    bool (*has_member_pointer)(Parser&, Ftl::Type* t) = nullptr;
    Expr* (*member_nulls)(Parser&, Expr* obj) = nullptr;
    void (*member_data)(Parser&, Var* in, u32 offset, const Expr*) = nullptr;
    void (*member_call)(Parser&, Expr* bound, Ftl::Type* t) = nullptr;
    Expr* (*member_cast)(Parser&, Expr*, Ftl::Type* to, i64 delta) = nullptr;
    IR::Inst* (*load_member)(IR::Lowerer&, const Ftl::Type*, IR::Inst* addr, u8 tb, bool vol) = nullptr;
    void (*store_member)(IR::Lowerer&, const Ftl::Type*, IR::Inst* addr, IR::Inst* v, u8 tb, bool vol) = nullptr;
    void (*null_members)(IR::Lowerer&, IR::Inst* addr, const Ftl::Type*) = nullptr;
    // itanium: __float128 as a type of its own, and e as the same value of type t.
    Ftl::Type* (*float128_type)(Parser&) = nullptr;
    Expr* (*retyped)(Parser&, Expr* e, Ftl::Type* t) = nullptr;
    // naming: a template's declaration is read once more, for its exact words: decltype, the size of an array, an
    // argument, auto, the constraints.
    Ftl::Type* (*exact_decltype)(Parser&) = nullptr;
    bool (*exact_size)(Parser&, i64& n) = nullptr;
    bool (*exact_value)(Parser&, Vec<TArg>& args, bool type_param) = nullptr;
    Ftl::Type* (*exact_auto)(Parser&, const Ftl::Type* t, u8 cv, bool decltype_auto) = nullptr;
    void (*exact_constraints)(Parser&, TemplateDef*) = nullptr;
    // other_std: std is a namespace of the program's own headers. Its macros and directories (strict: -std=c++NN; dirs
    // may be null); the predefined macros; what FTLC's own library calls coroutine_handle<P> there; <=> (FTLC's three
    // types inside, the classes of <compare> outside: which one t is, or -1; into and out of them); a builtin's
    // function by its name; a function of the program with the name of one of the library's.
    void (*unit)(bool cxx, bool strict, Vec<String>* dirs, String& macros) = nullptr;
    void (*predefined)(Preprocessor&) = nullptr;
    Expr* (*std_handle)(Parser&, SrcLoc) = nullptr;
    int (*ordering_kind)(const Parser&, const Ftl::Type* t) = nullptr;
    Expr* (*ordering_in)(Parser&, Expr*) = nullptr;
    Expr* (*ordering_out)(Parser&, Expr*, Ftl::Type* as) = nullptr;
    Func* (*builtin_function)(Parser&, StringView name, SrcLoc) = nullptr;
    bool (*of_library)(const Parser&, const Entry*) = nullptr;
    Func* (*beside_library)(Parser&, Func*, const Entry& was) = nullptr;
    // other_std: exceptions are those of that library: thrown (p has its value), thrown again, counted (more: one more
    // holds it), what a handler gets at its begin and end, the object as a base, an exception_ptr's object and throwing
    // that, typeid of a null pointer.
    Expr* (*exc_thrown)(Parser&, Var* p, Ftl::Type* t, SrcLoc) = nullptr;
    Expr* (*exc_rethrow)(Parser&, SrcLoc) = nullptr;
    Expr* (*exc_count)(Parser&, Expr* obj, bool more, SrcLoc) = nullptr;
    Expr* (*exc_begin_catch)(Parser&, SrcLoc) = nullptr;
    Expr* (*exc_end_catch)(Parser&, SrcLoc) = nullptr;
    Expr* (*exc_caught)(Parser&, Ftl::Type* base, SrcLoc) = nullptr;
    Expr* (*exc_held)(Parser&, Expr* obj, SrcLoc) = nullptr;
    Expr* (*exc_rethrow_held)(Parser&, Expr* held, Ftl::Type* pointer, SrcLoc) = nullptr;
    Expr* (*exc_bad_typeid)(Parser&, SrcLoc) = nullptr;
    // class_tables: all code is there; the start code is in its order.
    void (*finished)(Parser&) = nullptr;
    void (*start_code)(Parser&) = nullptr;
    // The program is parsed. Called until nothing changes any more.
    bool (*finish)(Parser&) = [](Parser&) { return false; };

    // The module has its global variables; it has its functions (lowered: a function's, or null).
    void (*globals)(IR::Module&, Ftl::Program&) = [](IR::Module&, Ftl::Program&) {};
    void (*functions)(IR::Module&, const Ftl::Program&, const std::function<IR::Function*(const Func*)>& lowered) =
        [](IR::Module&, const Ftl::Program&, const std::function<IR::Function*(const Func*)>&) {};
    // dynamic_image: the address of global id, or null for the usual one. fn_addresses: that of function number id; a
    // load that always gives the same.
    IR::Inst* (*global_addr)(IR::Lowerer&, i64 id) = [](IR::Lowerer&, i64) -> IR::Inst* { return nullptr; };
    IR::Inst* (*function_addr)(IR::Lowerer&, i64 id, const Ftl::Type* t) = nullptr;
    bool (*constant_load)(const IR::Module&, const IR::Inst*) =
        [](const IR::Module&, const IR::Inst*) { return false; };

    // objects: writes the module, whose machine code is made, as a .o file. The link of such files: true if there are
    // any (forked runs a function in a process of its own). Before an executable is laid out; its code stands.
    // dynamic_image: a call for a thread-local's address, made otherwise; a call at a function's end that may not
    // become a jump.
    void (*object)(Backend::Executable&, const char* path, int opt_level) = nullptr;
    bool (*link_objects)(Options&, const std::function<int(const char* what, const std::function<int()>&)>& forked, int& status) =
        [](Options&, const std::function<int(const char*, const std::function<int()>&)>&, int&) { return false; };
    void (*link)(Backend::Executable&) = [](Backend::Executable&) {};
    void (*code)(Backend::Executable&) = [](Backend::Executable&) {};
    bool (*thread_local_call)(Backend::FuncGen&, const IR::Inst* call) =
        [](Backend::FuncGen&, const IR::Inst*) { return false; };
    bool (*stays_call)(const Backend::FuncGen&, const IR::Inst* call) =
        [](const Backend::FuncGen&, const IR::Inst*) { return false; };
    // dynamic_image: more globals that are used. The image is laid out. fn_addresses: where function k is in the code,
    // or -1.
    void (*live)(const IR::Module&, Vec<u8>& live, Vec<i32>& work) = [](const IR::Module&, Vec<u8>&, Vec<i32>&) {};
    void (*image)(const Backend::LinkImage&, const IR::Module&, const Image&, const std::function<u8*(u64)>& at) =
        [](const Backend::LinkImage&, const IR::Module&, const Image&, const std::function<u8*(u64)>&) {};
    i64 (*function_at)(const IR::Module&, i64 k) = nullptr;
};

inline const Hooks* hooks = nullptr;
inline bool fn_addresses = false;   // a pointer to a function is its address
inline bool dynamic_image = false;  // what is written is linked with other files when it is loaded
inline bool class_tables = false;   // an object, an exception and a callable hold the address of a record, not a number of the program
inline bool itanium = false;        // classes, names and pointers to members are those of g++ and clang (the Itanium C++ ABI)
inline TemplateDef* naming = nullptr;  // the template whose exact words are read; inexact: they weren't all understood
inline bool inexact = false;
inline Ftl::Type* float128 = nullptr;  // __float128, if it isn't _Float128
inline bool other_std = false;      // the C++ library is one of the program's headers, not FTLC's
inline u32 std_symbol = 0;          // the program's word std, and its namespace, once there
inline u32 std_ns = ~0u;
inline i64 cxx_year = 0;            // of -std=c++NN; 0: none was asked for
inline constexpr u8 call_stays = 3;  // Expr::bit_offset of a call, Inst::spare: never inlined
inline const Overrider* overrider = nullptr;  // class_tables: what Parser::build_dispatcher writes a call of, instead of a choice
inline bool objects = false;        // -c writes machine code, not the source for a later link
inline bool instantiating = false;  // class_tables: the declaration being read is an explicit instantiation's
inline bool other_malloc = false;   // malloc isn't FTLC's, as if the program defined it
inline u16 image_headers = 0;       // program headers that Hooks::image adds
inline int exc_number(Parser& p, int id) { return class_tables ? hooks->exc_number(p, id) : id; }
struct State {  // the plugin's own data in a Program or a Module
    mutable std::shared_ptr<void> data;
    template <class T> T& as() const {
        if (!data) data = std::make_shared<T>();
        return *static_cast<T*>(data.get());
    }
};

}
#endif
