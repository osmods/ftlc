// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

// What a plugin can change in the compiler itself, by topic. A topic is an object with a switch and the functions of the plugin that
// FTLC calls when it is on; the places that do are all written like
//     if (Plugin::exceptions.on) return Plugin::exceptions.current(*this);
// Without plugins the switch is a constant, false, and such a line is no code.
#pragma once
#include "support/common.h"
#include <functional>
#include <memory>
#include <utility>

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
struct FuncDebug;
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
    [[maybe_unused]] usize tail_off;  // (only plugins read it)
    usize data_off;
    u64 image_base;
    usize text_off;
    const Vec<u64>& at;
    const Vec<u8>& live;
    u64 tls_start, tls_size, tls_init;
    u32 tls_align;
    u64 thread_pointer;  // the address in the image that stands for it: a thread-local's distance is from here
    u64 data_addr, end, align;
};

// What a Mach-O image shares with others. 'plan' is asked before it is laid out, 'fill' after.
struct MachImage {
    enum Type : u8 { Program = 2, Library = 6, Bundle = 8 };  // Bundle: a library that is only opened by dlopen
    Type type = Program;
    u32 platform = 1;                             // what it is for: macOS, 2 iOS, 7 its simulator
    String name = {};                             // a Library's
    u32 version = 0x10000, compatible = 0x10000;  // its own, and the oldest whose programs can use it: 1.2.3 is 0x10203
    u32 oldest = 11 << 16, sdk = 14 << 16;        // the first version of that system it runs on, and the one it is made for
    // Loaded with it. command: LC_LOAD_DYLIB, LC_LOAD_WEAK_DYLIB (it may be missing), LC_REEXPORT_DYLIB (its symbols count as
    // this library's) and so on
    struct Needed { String name; u32 command = 0xc; };
    Vec<Needed> libraries = {};
    Vec<String> run_paths = {};
    // More sections, behind FTLC's in their segment: Apple's loader finds start functions, exception tables and the like by
    // the name or the type of their section. In each stand the globals that 'section' puts there, then 'size' bytes that
    // 'fill' writes, at the address 'at'. Nothing in __TEXT can hold an address.
    enum Segment : u8 { Text, Constant, Data };  // __TEXT, __DATA_CONST, __DATA
    struct Section { String name; Segment segment; u32 type; u64 size = 0, at = 0; };
    Vec<Section> sections = {};
    // For 'fill': the addresses of the code, of the thread-locals' initial values and of each global, and whether it is used.
    u64 text = 0, tls_start = 0;
    const Vec<u64>* at = nullptr;
    const Vec<u8>* live = nullptr;
    std::function<u8*(u64)> bytes = {};  // the image's at an address
    enum : int { System = -1, Any = -2, Self = -3 };  // in place of a number in 'libraries': the C library, whichever has it, this one
    // The loader writes the symbol's address at 'at'. weak: several files may define it, and all use the first one's.
    struct Bind { u64 at; String symbol; i64 addend; int library; bool optional, weak; };
    struct Export { String symbol; u64 at; bool thread_local_, weak; };
    Vec<Bind> binds = {};
    Vec<Export> exports = {};
};

// What a Windows program or DLL shares with others.
struct PeImage {
    String name = {};  // a library's; empty: that of the file
    u64 entry = 0;     // a library's: the address of its DllMain, or 0
    u64 tls = 0;       // the address of its TLS directory, or 0
    // The addresses of the code, of the thread-locals (tls_init: how many of their last bytes aren't zero) and of each global.
    u64 text = 0, tls_start = 0, tls_init = 0, tls_size = 0;
    u32 tls_align = 0;
    bool library = false;  // a DLL
    const Vec<u64>* at = nullptr;
    const Vec<u8>* live = nullptr;
    std::function<u8*(u64)> bytes = {};  // the image's at an address
    struct Bind { u64 at; String symbol, library; };  // the loader writes the symbol's address at 'at'
    struct Export { String symbol; u64 at; };
    Vec<Bind> binds = {};
    Vec<Export> exports = {};
    Vec<u64> words = {};  // more places that hold an address of the image
    const Vec<Backend::FuncDebug>* frames = nullptr;  // of each function in the code, with Shared::frame_rows
    struct Unwind { u64 from, to; Vec<u8> info; };    // how the loader gets out of the code between two addresses (UNWIND_INFO)
    Vec<Unwind> unwind = {};
};

// The one function that a call in a class table goes to: impl, for the part at 'at' of a c; impl's own part is at 'to'.
struct Overrider {
    Ftl::Type* c;
    Func* impl;
    u32 at, to;
};

// A function of the plugin. One it leaves out answers null, 0, false or "": FTLC does what it does without plugins.
template <class F> struct Hook;
template <class R, class... A> struct Hook<R(A...)> {
    R (*f)(A...) = nullptr;
    constexpr Hook() = default;
    template <class L> constexpr Hook(L l) : f(l) {}
    R operator()(A... a) const {
        if (f) return f(static_cast<A&&>(a)...);
        if constexpr (!__is_void(R)) return R{};
    }
};
// One that has to be there when its topic is on.
template <class F> struct Must : Hook<F> {
    using Hook<F>::Hook;
    template <class... A> decltype(auto) operator()(A&&... a) const {
        if (!this->f) missing(this);
        return this->f(static_cast<A&&>(a)...);
    }
};

#ifdef FTLC_PLUGINS
#define FTLC_TOPIC inline
#else
#define FTLC_TOPIC inline constexpr
#endif

// ---- The command and the program as a whole ----

// The command line.
struct Driver {
    bool on = false;
    Hook<bool(Options&, int argc, char** argv, int& i)> option;  // argv[i]: true if it is the plugin's; it may take what follows
    Hook<void(Options&, i64 cxx_year)> options;                  // all are read; the NN of -std=c++NN, or 0
    Hook<void(const LinkFlags&)> flags;                          // the code's flags are set
    Hook<void(Hasher&)> key;                                     // what the build cache goes by
};
FTLC_TOPIC Driver driver;

// The program's text, before it is parsed.
struct Source {
    bool on = false;
    Hook<void(LexResult&, usize from, bool cxx)> tokens;                           // before attributes are taken out
    Hook<String(StringView spelling)> number;  // how FTLC writes a number with a suffix it may not know, or ""
    Hook<u32(const LexResult&, StringView name, usize at)> attribute;              // a word in an attribute: its value, or 0
    Hook<void(Parser&, const Func*, const StructDef*, u32 ns, u32 value)> attributed;  // what has it: one of the three
    Must<Ftl::Type*(Parser&, Ftl::Type* to)> pointer;  // what a '*' in a declaration makes of 'to', if 'tokens' set its suffix
};
FTLC_TOPIC Source source;

// A program or a module as a whole, from the end of its parse to the file.
struct Whole {
    bool on = false;
    bool other_malloc = false;  // malloc isn't FTLC's, as if the program defined it
    bool system_threads = false;  // arm64: threads are glibc's, which has thread-locals above the thread pointer, not below
    u16 image_headers = 0;      // program headers that 'image' adds
    Hook<bool(Parser&)> finish;       // it is parsed; called until nothing changes any more (true: something did)
    Hook<void(Parser&)> finished;     // all code is there
    Hook<void(Parser&)> start_code;   // the start code is in its order
    Hook<void(IR::Module&, Ftl::Program&)> globals;  // the module has its global variables
    Hook<void(IR::Module&, const Ftl::Program&, const std::function<IR::Function*(const Func*)>& lowered)> functions;  // and its functions
    Hook<void(Backend::Executable&)> link;  // before an executable is laid out
    Hook<void(Backend::Executable&)> code;  // its code stands
    Hook<void(const Backend::LinkImage&, const IR::Module&, const Image&, const std::function<u8*(u64)>& at)> image;  // it is laid out
};
FTLC_TOPIC Whole whole;

// ---- Functions ----

// Calls of functions by their names.
struct Calls {
    bool on = false;
    Hook<Func*(Parser&, Func* f, SrcLoc)> target;                      // the function to call when f is; null: f
    Hook<Expr*(Parser&, Func* f, Vec<Expr*>& args, SrcLoc)> make;      // a call of f, made in another way
    Hook<Expr*(Parser&, StringView name, SrcLoc)> builtin;             // a name the plugin builds in
    Hook<bool(Parser&, StringView name, Vec<Expr*>& args, SrcLoc, Expr*& made)> stdio;  // printf, scanf and the like: true: made, or null for an ordinary call
};
FTLC_TOPIC Calls calls;

// A pointer to a function is its address, not its number. In the front end a constant that names one is still its number.
struct FunctionPointers {
    bool on = false;
    Must<void(Parser&, Var* in, u32 offset, i64 id)> put;              // static data holds the address of function number id
    Must<Var*(Parser&, i64 id)> variable;                              // the variable that stands for it in relocations
    Must<i64(const Ftl::Program&, const Var*)> number;                 // of the function a variable stands for, or 0
    Must<bool(Parser&, Func* d, Ftl::Type* fty, const String& key, bool open, const UnorderedMap<Func*, Vec<Ftl::Type*>>& via_base)>
        dispatcher;                                                    // writes d, which calls through pointers of type fty
    Must<Expr*(Parser&, Expr* fp, Ftl::Type* fty, Vec<Expr*>& args, SrcLoc)> call_variadic;  // a call through fp, of type fty with ...
    Must<Expr*(Parser&, Expr* ap, Ftl::Type* t, i64 step, SrcLoc)> next_argument;  // where va_arg finds it
    Must<IR::Inst*(IR::Lowerer&, i64 id, const Ftl::Type* t)> address;  // of function number id, as a t
    Hook<bool(const IR::Module&, const IR::Inst*)> constant_load;      // a load that always gives the same
    Must<i64(const IR::Module&, i64 id)> position;                     // in the code, or -1
};
FTLC_TOPIC FunctionPointers function_pointers;

// The output is a shared library, or a program that uses some: the loader links it with other files.
struct Shared {
    bool on = false;
    bool frame_rows = false;  // FuncDebug::cfi, where a function keeps what, is made without -g too (x86-64)
    Hook<void(Parser&, Var*, u32 ns, bool is_inline, bool local)> declared;  // a global variable (local: by an extern in a function)
    Hook<bool(Parser&, const Func*, StringView name)> elsewhere;             // a declared function isn't the C library's of that name
    Hook<Expr*(Parser&, SrcLoc)> thread_object;  // what else a thread does when it has made a function's thread_local object
    Hook<IR::Inst*(IR::Lowerer&, i64 id)> address;                           // of global id; null: as usual
    Hook<void(const IR::Module&, Vec<u8>& live, Vec<i32>& work)> live;       // more globals that are used
    Hook<bool(Backend::FuncGen&, const IR::Inst* call)> thread_local_call;   // writes a call for a thread-local's address
    Hook<bool(const Backend::FuncGen&, const IR::Inst* call)> stays_call;    // a call at a function's end may not become a jump
    Must<void(const IR::Module&, MachImage&)> plan;                          // (Mach-O)
    Must<u32(const IR::Module&, i32 global)> section;                        // (Mach-O) in which of MachImage::sections it stands, from 1; 0: none
    Must<void(const IR::Module&, MachImage&)> fill;                          // (Mach-O)
    Must<void(const IR::Module&, PeImage&)> fill_pe;                         // (Windows) it is laid out
};
FTLC_TOPIC Shared shared;

// -c writes machine code, not the source for a later link; and the link of such files.
struct Objects {
    bool on = false;
    Must<void(Backend::Executable&, const char* path, int opt_level)> write;  // a module as a .o file
};
FTLC_TOPIC Objects objects;
struct ObjectLink {
    bool on = false;
    // true: there were .o files, and they are linked (forked: runs a function in a process of its own)
    Hook<bool(Options&, const std::function<int(const char* what, const std::function<int()>&)>& forked, int& status)> files;
};
FTLC_TOPIC ObjectLink object_link;

// ---- C++ between files that are compiled apart ----

// What the name of a thing in another file has to say about it.
struct Names {
    bool on = false;
    Must<void(Parser&, const Ftl::Type*, StructDef* owner, u32 name, bool alias)> type;  // an enum, or a typedef
    Must<void(Parser&, const Func*)> inline_member;  // it says inline in its class
    Must<void(Parser&, const Var*, StructDef* of, u32 name)> static_member;  // a data member
    Must<void(Parser&, const Func*, TemplateDef*, const Vec<TArg>&)> function_instance;  // the instance of the template for these arguments
    Must<void(Parser&, const Var*, TemplateDef*, const Vec<TArg>&)> variable_instance;  // the same
    Must<void(Parser&, TemplateDef*, const Vec<TArg>&)> constant_instance;  // of a variable template; used next
    Must<void(Parser&, const Var*)> constant_object;                        // the constant used last is this variable
    // An explicit specialization, declared from a token on or inline or not; true: it is only declared.
    Must<bool(Parser&, Ftl::Type* cls, Func* f, Var* v, usize from, bool is_inline)> specialized;
    Must<void(Parser&, const Var*)> late_value;  // it has its value outside its class or first declaration
    Must<void(Parser&, Var* g, Ftl::Type* t)> type_info;  // g is t's
};
FTLC_TOPIC Names names;

// Explicit instantiation: template int f<int>(int);
struct Instantiation {
    bool on = false;
    bool reading = false;                                              // the declaration being read is one
    Must<bool(Parser&, usize at)> declaration;                         // what follows 'template', if FTLC doesn't do it itself
    Must<bool(Parser&, Ftl::Type* cls, u32 name, Ftl::Type* fty)> function;  // the function it names, in cls or null
    Must<bool(Parser&, TemplateDef*, const Vec<TArg>& args)> instance;       // the instance of a template it names
    Must<void(Parser&, TemplateDef*, const Vec<TArg>& args)> specialization;  // one with a body: made too
    Must<void(Parser&, Func*)> asked;                                  // for this instance
    Must<bool(Parser&, Func*)> asked_member;                           // as part of its class; false: not to be made
};
FTLC_TOPIC Instantiation instantiation;

// An object holds the address of its class's table, not its class's number.
struct Classes {
    bool on = false;
    Must<Expr*(Parser&, Ftl::Type* cls, Expr* obj)> store;         // writes the address into an object
    Must<Expr*(Parser&, Ftl::Type* from, Var* p, SrcLoc)> place;   // where the whole object begins, seen from p
    Must<void(Parser&)> finish;                                    // writes the tables
    const Overrider* overrider = nullptr;                          // what Parser::build_dispatcher calls, instead of a choice
};
FTLC_TOPIC Classes classes;

// A std::function holds the address of a record, not its callable's number.
struct Callables {
    bool on = false;
    Must<Expr*(Parser&, Ftl::Type* cls, Ftl::Type* fty, i64 number)> value;       // what stands for a callable
    Must<void(Parser&, Func* d, Stmt* body, usize entry)> entry;  // d's code to call (1) or copy (0) one of another file
};
FTLC_TOPIC Callables callables;

// Exceptions: a type's number in one file says nothing in another.
struct Exceptions {
    bool on = false;
    Hook<Expr*(Parser&, Var* p, Ftl::Type* t, SrcLoc)> alloc;  // p = the memory for one of type t
    Must<int(Parser&, int id)> number;                         // what stands for the type with this exc_type_id
    Must<bool(Parser&, const Func*)> may_raise;                // whether a call can come back with an exception
    Must<void(Parser&)> current;                               // the code of std::current_exception and the like
    Must<void(Parser&)> finish;                                // the program is parsed: what is thrown from outside
};
FTLC_TOPIC Exceptions exceptions;

// ---- The forms of g++ and clang (the Itanium C++ ABI) ----

// The layout of classes, and what the runtime library gets to see of it.
struct Abi {
    bool on = false;
    bool cookie_start = false;  // the count of new[] stands 8 bytes after the allocation's start, which has 16 bytes at least in front of the array
    bool cxx11_pod = false;     // what has no tail for others is a POD of C++11, not of C++03
    Must<u32(Parser&, Ftl::Type* cls, u32& align, u32 align_as, u32 empties)> place_virtual_bases;  // the size with them
    Must<Ftl::Type*(Parser&, Ftl::Type* cls)> primary_base;            // the base whose table it shares, or null
    Must<bool(Parser&, Func* m, Func* v)> new_slot;                    // m gets another slot than v, which it overrides
    Must<Expr*(Parser&, Expr* obj, const VBase&)> virtual_base;        // that part of obj
    Must<Expr*(Parser&, Ftl::Type* base, Expr* arg)> pass_tables;      // before the constructor or destructor of a part
    Must<Expr*(Parser&, Ftl::Type* cls, Expr* self, Var* sub)> enter_tables;  // at the start of one
    Must<void(Parser&, const Var* p, Expr* obj)> part;                 // p points to this part of an object in the making
    Must<Expr*(Parser&, Var* p, SrcLoc)> adjusted_this;                // 'this' as an overrider wants it
    Must<Expr*(Parser&, Var* p, Var* code, SrcLoc)> caught_base;       // a caught class's base
    Must<Expr*(Parser&, Ftl::Type* t, Ftl::Type* as, SrcLoc)> type_id;  // typeid(t), an object of type 'as': std::type_info
    Must<Expr*(Parser&, Ftl::Type* t, Var* p, Expr* usual, SrcLoc)> delete_object;  // delete p by a virtual destructor; usual: FTLC's code
    Must<Expr*(Parser&, u32 name, Var*, Var* guard, Expr* init, Expr* done, SrcLoc)> static_guard;  // a static variable's start
    Must<void(Parser&, const Func*, u32 label)> labelled;              // a function with asm("name")
};
FTLC_TOPIC Abi abi;

// Pointers to members, in memory.
struct MemberPointers {
    bool on = false;
    Must<bool(Parser&, Ftl::Type* t)> inside;                  // t has one to data, whose null isn't 0
    Must<Expr*(Parser&, Expr* obj)> nulls;                     // code that sets those in obj to null, or null
    Must<void(Parser&, Var* in, u32 offset, const Expr*)> put;  // one to a function, in static data
    Must<void(Parser&, Expr* bound, Ftl::Type* t)> call;  // bound: (object's address, pointer): becomes ('this', function's address)
    Must<Expr*(Parser&, Expr*, Ftl::Type* to, i64 delta)> cast;  // to one of another class
    Must<IR::Inst*(IR::Lowerer&, const Ftl::Type*, IR::Inst* addr, u8 tb, bool vol)> load;  // gives FTLC's form of it
    Must<void(IR::Lowerer&, const Ftl::Type*, IR::Inst* addr, IR::Inst* v, u8 tb, bool vol)> store;  // v: in FTLC's form
    Must<void(IR::Lowerer&, IR::Inst* addr, const Ftl::Type*)> set_null;  // those in a t
};
FTLC_TOPIC MemberPointers member_pointers;

// The exact words of a template's declaration, for its instances' names: it is read once more.
struct ExactWords {
    bool on = false;
    Must<void(Parser&)> lost;                                  // something isn't kept: the name can't be exact
    Must<Ftl::Type*(Parser&)> decltype_;  // reads 'decltype(...)'; a type that stands for it
    Must<bool(Parser&, i64& n)> array_size;                    // true: read; n stands for it
    Must<bool(Parser&, Vec<TArg>& args, bool type_param)> argument;  // true: read
    Must<Ftl::Type*(Parser&, const Ftl::Type* t, u8 cv, bool decltype_auto)> auto_;  // a type that stands for 'auto' as the declaration's type
    Must<void(Parser&, TemplateDef*)> constraints;  // the template's, at the end of its declaration
    const TemplateDef* of = nullptr;  // the template that is read
};
FTLC_TOPIC ExactWords exact_words;

// ---- Another library ----

// The program's own headers have the C library's functions, and std as a namespace; FTLC's library is still there for FTLC's own code.
struct Library {
    bool on = false;
    bool new_outside = false;                                          // operator new and delete are the library's
    bool c_only = false;                                               // the C++ library is FTLC's: only the C library is another one
    u32 std_ns = ~0u;                                                  // its namespace, once it was opened
    Hook<void(Parser&, u32 name, u32 ns)> opened;                      // a namespace at the top
    Must<void(bool cxx, bool strict, Vec<String>* dirs, String& macros)> unit;  // for a file; strict: -std=c++NN; dirs: or null
    Must<void(Preprocessor&)> predefined;                              // its predefined macros
    Hook<bool(const Preprocessor&, u32 name)> unseen;                  // #ifdef finds no such macro here, though there is one
    Hook<String(const String& dir, StringView name)> header;           // another path in dir where <name> can be, or ""
    Hook<StringView(const String& path)> text;                         // what is read in place of that header's file, or ""
    Must<Func*(Parser&, StringView name, SrcLoc)> builtin_function;    // what a builtin calls, or null
    Must<bool(const Parser&, const Entry*)> owns;                      // a name is FTLC's library's
    Must<Func*(Parser&, Func*, const Entry& was)> beside;              // the program has a function of that name too
    Must<int(const Parser&, const Ftl::Type* t)> ordering_kind;        // which class of <compare> t is, or -1
    Must<Expr*(Parser&, Expr*)> ordering_in;                           // such an object as FTLC's type for <=>
    Must<Expr*(Parser&, Expr*, Ftl::Type* as)> ordering_out;           // and back
};
FTLC_TOPIC Library library;

// Exceptions are those of another C++ library, which throws, counts and frees them (libstdc++'s __cxa_throw ...).
struct LibraryExceptions {
    bool on = false;
    Must<Expr*(Parser&, Var* p, Ftl::Type* t, SrcLoc)> thrown;  // throw: p has the value
    Must<Expr*(Parser&, SrcLoc)> rethrow;                       // throw;
    Must<Expr*(Parser&, SrcLoc)> begin_catch;                   // a handler begins
    Must<Expr*(Parser&, Ftl::Type* base, SrcLoc)> caught;       // the address of what it caught, as a base
    Must<Expr*(Parser&, SrcLoc)> end_catch;                     // a handler ends
    Must<Expr*(Parser&, Expr* obj, SrcLoc)> hold;               // one more holds the exception
    Must<Expr*(Parser&, Expr* obj, SrcLoc)> release;            // one less
    Must<Expr*(Parser&, Expr* obj, SrcLoc)> held;               // what an exception_ptr has of it
    Must<Expr*(Parser&, Expr* held, Ftl::Type* pointer, SrcLoc)> rethrow_held;  // std::rethrow_exception
    Must<Expr*(Parser&, SrcLoc)> bad_typeid;                    // typeid of a null pointer
    Must<Expr*(Parser&, SrcLoc)> bad_cast;                      // dynamic_cast to a reference that can't be
};
FTLC_TOPIC LibraryExceptions library_exceptions;

// ---- More types ----

// Complex types FTLC doesn't have.
struct ComplexTypes {
    bool on = false;
    Hook<bool(const Ftl::Type* t)> is;                                       // t is one
    Hook<Ftl::Type*(Parser&, Ftl::Type* part)> type;                         // the one of two such parts
    Hook<Expr*(Parser&, Ftl::Type* t, Expr* re, Expr* im, SrcLoc)> make;  // a number of type t, or null: as usual
    Hook<Expr*(Parser&, Expr*, Ftl::Type* t)> convert;                       // a real or complex number to a complex type
    Hook<StringView(Parser&, StringView name, const Vec<Expr*>& args)> function;  // the runtime's for them, or ""
};
FTLC_TOPIC ComplexTypes complex_types;

// __float128 is another type than _Float128.
struct Float128 {
    bool on = false;
    Must<Ftl::Type*(Parser&)> type;  // __float128
    Must<Expr*(Parser&, Expr* e, Ftl::Type* t)> retyped;     // e as the same value of type t
    Ftl::Type* own = nullptr;                                // __float128, once it was named
};
FTLC_TOPIC Float128 float128;

// The sizes of C's basic types, if they aren't the target's: Windows' compilers have 4, 2 and 8. FTLC's own library keeps its types.
// (Macros such as __SIZEOF_LONG__ and __WCHAR_TYPE__ are the plugin's to define.)
struct CTypes {
    bool on = false;
    u8 long_size = 8, wchar_size = 4, long_double_size = 16;  // (long double: only without x87's, -fno-x87-long-double)
    // Bit-fields as Microsoft's compiler places them: each takes its whole type, and only those of types of the same size share one.
    bool whole_bit_units = false;
    bool int_enums = false;  // C: an enum without negative values is an int too, not an unsigned int
};
FTLC_TOPIC CTypes c_types;
inline bool short_long() { return c_types.on && c_types.long_size == 4; }
inline bool short_wchar() { return c_types.on && c_types.wchar_size == 2; }

// Every topic, for what follows.
#define FTLC_TOPICS(X) X(Driver, driver) X(Source, source) X(Whole, whole) X(Calls, calls)                                     \
    X(FunctionPointers, function_pointers) X(Shared, shared) X(Objects, objects) X(ObjectLink, object_link) X(Names, names)    \
    X(Instantiation, instantiation) X(Classes, classes) X(Callables, callables) X(Exceptions, exceptions) X(Abi, abi)          \
    X(MemberPointers, member_pointers) X(ExactWords, exact_words) X(Library, library) X(LibraryExceptions, library_exceptions) \
    X(ComplexTypes, complex_types) X(Float128, float128) X(CTypes, c_types)

// What a plugin has in Plugin::hooks: the topics it takes part in. Only one plugin can.
struct Hooks {
#define FTLC_MEMBER(TYPE, NAME) TYPE NAME;
    FTLC_TOPICS(FTLC_MEMBER)
#undef FTLC_MEMBER
};
#ifdef FTLC_PLUGINS
inline void take(const Hooks& h, const char* plugin) {
    static const char* taken = nullptr;
    if (taken) {
        std::fprintf(stderr, "ftlc: the plugins %s and %s both have hooks: only one plugin can\n", taken, plugin);
        std::_Exit(1);
    }
    taken = plugin;
#define FTLC_TAKE(TYPE, NAME) NAME = h.NAME;
    FTLC_TOPICS(FTLC_TAKE)
#undef FTLC_TAKE
}
#endif
// (a topic is 'on' and small data, as big as a pointer, then its hooks, each of them a pointer, then other data)
[[noreturn]] inline void missing(const void* hook) {
    const char* at = static_cast<const char*>(hook);
#define FTLC_FIND(TYPE, NAME)                                                                                                \
    if (const char* t = reinterpret_cast<const char*>(&NAME); at >= t && at < t + sizeof NAME)                               \
        fatal_printf("FTLC needs hook %d of the topic %s, which the plugin leaves out (src/plugin/hooks.h)",                  \
                     int((at - t) / isize(sizeof(void*))), #NAME);
    FTLC_TOPICS(FTLC_FIND)
#undef FTLC_FIND
    fatal("FTLC needs a hook that the plugin leaves out (src/plugin/hooks.h)");
}
// Ends the compiler if a topic is on whose places this target's part of FTLC doesn't have.
inline void check_target() {
    const bool linux = target_os_linux;
    if (shared.on && !linux && !target_os_macos && !target_os_windows) fatal("the plugin's topic shared needs Linux, macOS or Windows");
    if (objects.on && !linux && !target_os_macos && !target_os_windows) fatal("the plugin's topic objects needs Linux, macOS or Windows");
    if (function_pointers.on && !linux && !target_os_macos && !target_os_windows) fatal("the plugin's topic function_pointers needs Linux, macOS or Windows");
}

inline bool whole_program = true;  // false for -c
// -c writes the plugin's file, with machine code.
inline bool writes_object() { return objects.on && !whole_program; }

// The plugin's own data in a Program or a Module. It is made when it is first asked for, also by several threads at once.
struct State {
#ifdef FTLC_PLUGINS
    mutable std::shared_ptr<void> data;
    mutable Atomic<void*> made{nullptr};
    State() = default;
    State(const State& s) : data(s.data), made(data.get()) {}
    State& operator=(const State& s) { return data = s.data, made = data.get(), *this; }
    template <class T> T& as() const {
        if (void* p = made.load(std::memory_order_acquire)) return *static_cast<T*>(p);
        static Mutex making;
        std::lock_guard lock(making);
        if (!data) data = std::make_shared<T>(), made.store(data.get(), std::memory_order_release);
        return *static_cast<T*>(data.get());
    }
#endif
};

}
