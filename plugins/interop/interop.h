// The modes of the command line, and data shared by the front end, the IR and the ELF writer.
#pragma once
#include "support/common.h"
#include "targets.h"
#include <deque>
#include <functional>
#include <dirent.h>
#include <list>
#include <memory>
#include <set>

namespace Ftl {
struct Func;
struct Program;
struct Type;
struct Var;
namespace IR {
struct Function;
}
}

namespace Ftl::Ftlx {

bool same_type(const Type* a, const Type* b);
constexpr bool arm64 = arch_info.arch == Arch::A64;
constexpr bool apple = target_os_macos;
constexpr bool windows = target_os_windows;
constexpr bool supported = (target_is_x64 && (target_os_linux || windows)) || (arm64 && (target_os_linux || apple));
// With the system's C library FTLC's runtime and its threads stay, and use some of its functions (calls/system.cpp).
constexpr bool own_runtime = apple || windows;
// The processor in the names of files and in ELF.
constexpr const char* machine = arm64 ? "arm64" : "x86-64";
constexpr const char* machine_dir = arm64 ? "aarch64-linux-gnu" : "x86_64-linux-gnu";
constexpr u16 elf_machine = arm64 ? 183 : 62;
constexpr const char* loader_path = arm64 ? "/lib/ld-linux-aarch64.so.1" : "/lib64/ld-linux-x86-64.so.2";
constexpr const char* loader_name = arm64 ? "ld-linux-aarch64.so.1" : "ld-linux-x86-64.so.2";

// How the program is compiled. topics (interop.cpp) turns on what FTLC asks the plugin for it.
inline bool fn_addresses = false;   // a pointer to a function is its address
inline bool dynamic_image = false;  // what is written is linked with other files when it is loaded
inline bool class_tables =
    false;   // an object, an exception and a callable hold the address of a record, not a number of the program
inline bool itanium = false;        // classes, names and pointers to members are those of g++ and clang
inline bool other_std = false;      // the C++ library is one of the program's headers, not FTLC's
inline u32 std_symbol = 0;  // the program's word std
inline i64 cxx_year = 0;            // of -std=c++NN; 0: none was asked for
inline bool inexact = false;        // not every word of the template being read was understood

enum : u8 { ClsNone, ClsInteger, ClsSse, ClsSseUp, ClsX87, ClsMemory };

// The program may assign stdin, stdout or stderr: calls/stdio.cpp.
inline bool std_assigned = false;

// Shared libraries.
struct LibraryData {
    u64 value, size;
};
struct Library {
    String path, soname;
    UnorderedMap<String, String> defines;  // name -> version, or empty
    UnorderedSet<String> weak;  // (macOS) those of them that other files may define too
    Vec<String> needs;
    bool as_needed = false;
    bool object = false;  // stands for the .o files: nothing to load
    bool of_the_system = false;  // a part of the system's C or C++ library
    UnorderedMap<String, LibraryData> data;  // its variables
};
// A .o file of another compiler: object_link/foreign.h.
struct ForeignObject {
    String path;
    StringView bytes;
    bool member;  // of an archive: only linked if needed
    int number =
        -1;  // of a file by ftlc (-fobject-code): the link's main calls its start functions, which are named after it
    usize place = 0;  // in the command
};
// What ObjectIn reads (objects/object.h).
constexpr StringView object_magic = "FTLXOBJ1\n";
struct Object {
    String path, bytes;
};
struct Dynamic {
    Vec<ForeignObject> objects_of_others;
    Vec<String> objects_of_others_last;  // archives that are read if a name is missing at the end
    bool unit = false;  // -c -fobject-code: one file, compiled as a library is, written as such a .o
    bool bundle = false;  // macOS: 'shared', but only dlopen can open it
    bool names_c_library = false;  // Windows: an .obj file tells Microsoft's linker which one to add
    int unit_level = 0;
    bool meets() const {
        return unit || !objects_of_others.empty();
    }  // another file may have the same definitions: which of them are shared must be known
    String soname, runpath;
    u32 version = 0x10000, compatible = 0x10000;  // macOS
    u32 platform = 1, oldest = 11 << 16, sdk = 14 << 16;  // the system the files are made for, as in MachImage
    Vec<Library> libs;
    // Names a shared library keeps to itself: declared with visibility("hidden"), or not marked with
    // -fvisibility=hidden. (In a namespace: N::name.)
    UnorderedMap<u32, bool> hidden_names;
    UnorderedSet<String> own;  // --own: functions that stay ftlc's with the system's C library
    UnorderedSet<String> imported;  // Windows: declared with __declspec(dllimport)
    bool hidden_default = false;
    bool shared = false;
    bool export_all = false;
    bool system = false;  // the C library is the system's
    bool own_memory = false;
    bool owns(StringView n) const { return !own.empty() && own.contains(String(n)); }
    bool none = false;    // -nostdlib: there is none, and no startup code
    bool hidden(u32 name) const {
        auto it = hidden_names.find(name);
        return it == hidden_names.end() ? hidden_default : it->second;
    }
    bool foreign() const { return system || none; }  // printf is not the runtime's
    bool left_open() const { return target_os_windows && unit; }  // (Microsoft's linker adds the C library)
    bool active() const { return shared || export_all || system || !libs.empty(); }
    bool main_in_object = false;  // one of objects_of_others has it
    bool from_ftlc = false;       // one of them is by ftlc
    u64 objects_isa = 0;
};
inline Dynamic dyn;
// --own=memory: what one of these hands out, the others take back.
constexpr const char* memory_names[] = {"malloc", "free", "calloc", "realloc", "reallocarray", "aligned_alloc",
    "posix_memalign", "memalign", "valloc", "pvalloc", "malloc_usable_size", "free_sized", "free_aligned_sized"};
inline bool is_memory(StringView n) {
    for (const char* m : memory_names)
        if (n == m) return true;
    return false;
}
inline bool own_call = false;  // printf(...) is being compiled as fprintf(stdout, ...)
inline bool files_apart() {
    return !dyn.system || own_call || dyn.owns("fprintf");
}  // fprintf may be taken apart as FTLC does
inline bool own_printf() { return !dyn.foreign() && !std_assigned; }  // printf may be taken apart as FTLC does

inline int std_unordered = 2;  // what partial_ordering::unordered holds
// long double _Complex: rt/complex.c. The names stand here because every string in src/ is a name that all programs
// read (mkimage's compiler_names).
inline constexpr const char* cld[] = {"__ftl_cld_mk", "__ftl_cld_add", "__ftl_cld_sub", "__ftl_cld_mul",
    "__ftl_cld_div", "__ftl_cld_eq", "__ftl_cld_conj", "__ftl_cld_cproj", "__ftl_cld_neg"};
inline i64 cxx_standard = 0;  // the value of __cplusplus for the -std= that was asked for; 0: none was

// What the front end hands to lowering.
struct ProgramExt {
    Vec<Func*> fns;  // by number, from 0
    UnorderedMap<usize, i64> member_slots;  // -fabi=gnu: of a virtual function's number, what a pointer to it holds
    UnorderedMap<const Var*, usize> fn_vars;  // the target of a relocation that is a function's address: interop.h
    UnorderedMap<const Func*, String> imports;
    UnorderedSet<const Func*> marshalled;  // imports whose body rearranges the arguments
    UnorderedSet<String> optional;  // imports declared weak: null if nobody defines them
    UnorderedMap<const Var*, String> var_imports;
    Vec<Pair<String, usize>> exports;  // name, index in fns
    Vec<Pair<String, Var*>> var_exports;
    const Var* frames = nullptr;  // how the unwinder gets through this file's frames
    UnorderedSet<const Var*> shared_tls;  // exported thread-locals that several modules define
    UnorderedSet<const Var*>
        plain_tls;  // those of them without a constructor: nothing has to run before a thread's first use
    UnorderedSet<String> weak,
        hidden;  // exports of a .o file: others may define it too; stays in the program or library
    Vec<String> inside;  // of a .o file: functions of the C library that it calls and has compiled in
    UnorderedMap<const Var*, Func*> var_calls;  // errno: a function returns its address
    UnorderedSet<String> two_in_one;  // whole-object constructors and destructors that are also the part's: gnu_part
    UnorderedSet<const Func*> gives_this;  // Apple's ABI, beside constructors and destructors: they return 'this'
    Func* tls_get_addr = nullptr;
    isize start = -1;  // index in fns of the program's entry
    Vec<String> ns_names;  // by StructDef::ns: "a::b::"
    Vec<u32> sites;  // lines where a call's own place was asked for (std::source_location::current() as a default
                     // argument, __builtin_LINE())
    UnorderedMap<const Type*, String> enum_names;
    UnorderedSet<const Type*> local_enums;  // declared in a function: the name doesn't say which
};
bool gives_this(const ProgramExt& x, const Func* f);

// Where a frame table (library_exceptions/throw.cpp) has the address of the personality. Its head is 48 bytes long.
constexpr u32 frame_personality = 24;
// A word in static data that the ELF writer or the loader fills in.
struct Slot {
    enum Kind : u8 { Address, TlsModule, TlsOffset, TlsDescriptor, Jump, SelfDynamic, SelfAddress, SelfTls };
    String symbol;
    i64 addend = 0;
    i32 global;
    u32 offset;
    i32 own = -1;  // a thread-local of this module, instead of a symbol
    Kind kind;
    bool optional = false;
};
// What the link of other compilers' object files leaves to the ELF writer: object_link/foreign.cpp.
struct ForeignTarget {
    enum Kind : u8 { Null, Text, Data, Fn, Absolute, Frames };
    Kind kind = Null;
    i32 index = 0;  // Data: the global; Fn: the number in ModuleExt::fns
    u64 at = 0;     // Text: counted from Foreign::text; Frames: in Foreign::frames
};
struct ForeignFix {
    enum Kind : u8 {
        Pc32,
        Pc64,
        Abs32,
        Abs32S,
        Abs64,
        TpOff32,
        TpOff64,
        DtpOff32,
        DtpOff64,
        // In ARM64's instructions: a distance, the page or the last 12 bits of an address, parts of a thread-local's
        // distance from the thread's pointer.
        Call26,
        Imm19,
        Imm14,
        Adr21,
        Page21,
        Low12,
        Low15,
        TpHigh12,
        TpLow12,
        TpHigh16,
        TpLow16
    };
    ForeignTarget at, to;
    i64 addend;
    Kind kind;
    const String* from;
};
struct ForeignCopy {
    i32 global;
    Vec<String> names;
};
struct ForeignVar {  // one of theirs that the loader has to find
    String name;
    i32 global;
    u64 at, size;
};
struct Foreign {
    Vec<ForeignVar> vars;
    usize text = 0;
    Vec<ForeignFix> fixes;
    Vec<i32> keep;
    Vec<Pair<IR::Function*, u64>> fns;
    UnorderedMap<String, usize> canonical;  // functions of a library whose address is that of a jump in the program
    Vec<ForeignCopy> copies;
    i32 init = -1, fini = -1;
    Vec<u8> frames;  // macOS: their part of __eh_frame
    UnorderedMap<i32, u32> sections;  // macOS: globals that stand in a section of their own (Ftlx::MacSection)
};
enum MacSection : u32 { ThreadVars = 1, StartFunctions, FrameTable };  // (the order of Plugin::MachImage::sections)
struct ModuleExt {
    Foreign foreign;
    Vec<IR::Function*> fns;
    Vec<Pair<IR::Function*, String>> imports;  // of a .o file: the link puts the named function in its place
    Vec<Slot> slots;
    Vec<Pair<String, usize>> exports;
    Vec<Pair<String, i32>> var_exports;
    UnorderedSet<String> weak, hidden, optional, two_in_one;
    Vec<String> inside;
    UnorderedMap<i64, i32> var_slot;  // global -> the slot holding its address
    UnorderedMap<i64, i32> tls_slot;  // global -> its {module, offset} pair
    UnorderedMap<i64, i32> descriptors;  // macOS: a thread-local of this module -> its descriptor
    UnorderedMap<i64, Func*> var_call;
    Vec<i32> frames;  // globals in the form of .eh_frame
    UnorderedSet<i32> tls_direct;  // {module, offset} of a thread-local that a program's link may reach without a call:
                                   // direct_tls in object_link/foreign.cpp
    i32 slot0 = 0;
    i32 keep = -1;
    isize start = -1;
    Vec<u32>
        string_order;  // if an edit has put strings between others: Module::strings in the order they are laid out in
    Vec<u32> global_order;  // the same for Module::globals; those that come later stand behind them
    usize global_at(usize n) const { return n < global_order.size() ? global_order[n] : n; }
};

}

#include "interop/objects/object.h"
#include "interop/object_link/foreign.h"
#include "interop/object_link/macho_object.h"


// which constants name a function. With real function pointers the front end still folds a function's address to
// its number (Parser::func_id), and the type says that it is one: an Int node other than 0 (null) and -1 (never
// evaluated) whose type is a pointer to function is always such a number. A number the program itself turns into such a
// pointer, and an address it turns into something else, stays a Cast (Parser::scalar_cast). In static data an address
// is a relocation to a variable that stands for the function (ProgramExt::fn_vars).

namespace Ftl::Ftlx {
// -fabi=gnu: a pointer to a member function. In memory and between functions that others may call it is g++'s: two
// words {address, or 8 * slot + 1 if virtual; what to add to 'this'}. Inside a function it stays FTLC's one value: the
// first word, and the second from bit 48 on.
inline bool two_words(const Type* t) { return Plugin::is_member_function(t); }
// -fabi=gnu: a pointer to a data member. FTLC's value is the place + 1, 0 is null; g++ has the place and -1. Again only
// memory and calls from outside have g++'s; images of globals get it at the end (finish_classes).
inline bool data_member(const Type* t) { return Ftlx::itanium && t && t->mem_of && t->kind != TypeKind::Ptr; }
inline bool has_data_member(const Type* t) {
    if (t->kind == TypeKind::Array) return t->base && t->count > 0 && has_data_member(t->base);
    if (!t->is_struct()) return data_member(t);
    if (!t->sd || !t->sd->complete || t->sd->is_union) return false;
    for (const BaseSpec& b : t->sd->bases)
        if (has_data_member(b.ty)) return true;
    for (const Field& m : t->sd->fields)
        if (m.ty && m.ty->kind != TypeKind::Ref && has_data_member(m.ty)) return true;
    return false;
}
// f(place) for each of them in a t. One in a union isn't found: which member is alive isn't known.
template <class F> void each_data_member(const Type* t, u64 at, const F& f) {
    if (data_member(t)) return f(at);
    if (t->kind == TypeKind::Array && t->base && t->count > 0) {
        const bool any = has_data_member(t->base);
        for (i64 k = 0; any && k < t->count; ++k) each_data_member(t->base, at + u64(k) * t->base->size, f);
        return;
    }
    if (!t->is_struct() || !t->sd || !t->sd->complete || t->sd->is_union) return;
    for (const BaseSpec& b : t->sd->bases)
        if (!b.is_virtual) each_data_member(b.ty, at + b.offset, f);
    for (const Field& m : t->sd->fields)
        if (!m.variant && !m.in_union && m.ty && m.ty->kind != TypeKind::Ref) each_data_member(m.ty, at + m.offset, f);
}
constexpr i64 first_fn = 16;  // Parser::first_func_id
}
