#pragma once
// The command line and linking against shared libraries.
//   -freal-function-pointers  function pointers are code addresses
//   -shared                   write a shared library; -Wl,-soname,NAME  -Wl,-rpath,DIR
//   libX.so[.N], -lX          link against a shared library
//   --libc=system, --own=...  the system's C library, and what of it stays FTLC's; -nostdlib  none
//   -fclass-tables            C++ classes, exceptions and names across files (on where libraries need it)
//   -fabi=gnu                 classes and names as g++ and clang have them
//   -stdlib=libstdc++         g++'s C++ library, its headers and libraries; on macOS -stdlib=libc++, clang's
//   -c -fobject-code          .o files with machine code; .o and .a files of other compilers can be linked too
//   -rdynamic                 with one of the above: export the program's functions and the C runtime's
#include "interop/shared/elf.cpp"

namespace {

constexpr const char* system_lib_dirs[] = {
#if defined(FTL_ARCH_A64)
    "/lib/aarch64-linux-gnu", "/usr/lib/aarch64-linux-gnu", "/usr/aarch64-linux-gnu/lib", "/lib64",
#else
    "/lib/x86_64-linux-gnu", "/usr/lib/x86_64-linux-gnu", "/lib64",
#endif
    "/usr/lib64", "/lib", "/usr/lib"};

struct LinkArgs {
    Vec<Pair<String, usize>> files;  // and how many sources stand before it
    bool export_all = false, object_code = false;
    bool microsoft = false;  // Windows, --libc=system: Microsoft's C headers
    Optional<bool> tables;
    Optional<bool> std;    // -stdlib: another library than FTLC's
    bool own_abi = false;  // -fabi=ftlc stands there
    Vec<String> cxx_dirs;  // that one's headers
    Vec<String> c_dirs;    // --libc=system: the system's
};
LinkArgs link_args;

#include "interop/object_link/options.cpp"
#include "interop/shared/libraries.cpp"
#include "interop/calls/options.cpp"
#include "interop/library/options.cpp"

// What FTLC does differently when it links with other files.
void set_switches(const Ftl::Ftlx::Dynamic& d) {
    Ftl::Plugin::whole.other_malloc =
        d.system && !d.own_memory;  // the system's calloc knows which memory is zero already
    Ftl::Plugin::whole.system_threads = d.system && !Ftl::Ftlx::own_runtime;
    if (d.active()) Ftl::Ftlx::dynamic_image = true, Ftl::Plugin::whole.image_headers = Ftl::Backend::header_count;
}

#include "interop/objects/options.cpp"

// Windows: C's types have Microsoft's sizes, except with FTLC's own C library, whose functions take FTLC's.
void microsoft_types(Options& o) {
    Ftl::Plugin::c_types = {.on = true, .long_size = 4, .wchar_size = 2, .long_double_size = 8, .whole_bit_units = true, .int_enums = true};
    o.x87_long_double = Options::Tri::Off;
    String text = "#undef __LP64__\n#undef _LP64\n#undef __unix\n#undef __unix__\n#define _WIN32 1\n#define _WIN64 1\n";
    for (const auto& [name, value] : {Pair<const char*, const char*>{"LONG_MAX", "0x7fffffffL"}, {"SIZEOF_LONG", "4"}, {"LONG_WIDTH", "32"},
             {"SIZEOF_LONG_DOUBLE", "8"}, {"SIZEOF_WCHAR_T", "2"}, {"WCHAR_MAX", "0xffff"}, {"WCHAR_MIN", "0"}, {"WCHAR_TYPE", "unsigned short"},
             {"WCHAR_WIDTH", "16"}, {"SIZE_TYPE", "unsigned long long"}, {"PTRDIFF_TYPE", "long long"}, {"INTPTR_TYPE", "long long"},
             {"UINTPTR_TYPE", "unsigned long long"}, {"INT64_TYPE", "long long"}, {"UINT64_TYPE", "unsigned long long"},
             {"INTMAX_TYPE", "long long"}, {"UINTMAX_TYPE", "unsigned long long"}})
        text += std::format("#undef __{0}__\n#define __{0}__ {1}\n", name, value);
    // (in place of what <limits.h> and <stdint.h> have for FTLC's library)
    // (word for word as in Microsoft's <limits.h>, which then doesn't change them)
    text += "#define LONG_MAX 2147483647L\n#define LONG_MIN (-2147483647L - 1)\n#define ULONG_MAX 0xffffffffUL\n"
            "#define WCHAR_MAX __WCHAR_MAX__\n#define WCHAR_MIN 0\n";
    o.predefs = text + o.predefs;
}

// --libc=system on Windows: the directories that Visual Studio's command prompt names, as for cl, and the macros cl has.
void microsoft_headers(Options& o) {
    const char* const include = std::getenv("INCLUDE");
    if (!include || !*include)
        Ftl::fatal("--libc=system: INCLUDE isn't set, which names the directories of Microsoft's headers: use the command prompt of Visual Studio");
    for (StringView dir : Ftl::split(include, ';'))
        if (!dir.empty()) o.system_dirs.push_back(String(dir)), link_args.c_dirs.push_back(String(dir));
    const char* const tools = std::getenv("VCToolsVersion");  // ("14.50.35717": cl 19.50)
    const Vec<int> v = version_parts(tools && *tools ? tools : "14.40.0");
    const int version = (v[0] + 5) * 100 + (v.size() > 1 ? v[1] : 0);
    o.predefs += std::format("#define _MSC_VER {}\n#define _MSC_FULL_VER {}{:05}\n#define _MSC_BUILD 0\n", version, version, v.size() > 2 ? v[2] : 0);
    o.predefs += "#define _MSC_EXTENSIONS 1\n#define _M_X64 100\n#define _M_AMD64 100\n#define _INTEGRAL_MAX_BITS 64\n#define _MT 1\n"
                 "#define __ftlx_pragma(...) _Pragma(#__VA_ARGS__)\n#define __pragma(...) __ftlx_pragma(__VA_ARGS__)\n"
                 // (FTLC's of its <xmmintrin.h>: <winnt.h> declares a function and has other numbers)
                 "#undef _mm_prefetch\n#undef _MM_HINT_NTA\n#undef _MM_HINT_T0\n#undef _MM_HINT_T1\n#undef _MM_HINT_T2\n";
}

// Takes argv[i] (and what follows it) if it is one of ours.
bool interop_option(Options& o, int argc, char** argv, int& i) {
    const StringView a = argv[i];
    if (Ftl::Ftlx::supported && (a == "-freal-function-pointers" || a == "-fno-real-function-pointers"))
        return o.link.fn_addresses = a[2] == 'r', true;
    if (!Ftl::Ftlx::supported) return false;
    if (!a.starts_with("-")) {
        if (o.lang != Options::Lang::ByExtension || !(is_library(argv[i]) || is_foreign(argv[i]))) return false;
        link_args.files.push_back({argv[i], o.inputs.size()});
        return true;
    }
    if (a == "-fclass-tables" || a == "-fno-class-tables") return link_args.tables = a[2] == 'c', true;
    if (a == "-fabi=gnu" || a == "-fabi=ftlc")
        return Ftl::Ftlx::itanium = a.ends_with("gnu"), link_args.own_abi = !Ftl::Ftlx::itanium, true;
    if (a.starts_with("-fabi=")) Ftl::fatal("%s: the choices are -fabi=ftlc (the default) and -fabi=gnu", a.data());
    return std_option(o, a) || object_option(o, a) || apple_option(o, argc, argv, i) || dylib_option(argc, argv, i) || dyn_option(o, a) || libc_option(o, a);
}

// After all options are known: finds -lX as libX.so and settles the mode.
void link_inputs(Options& o) {
    Ftl::Ftlx::Dynamic& d = Ftl::Ftlx::dyn;
    if (!Ftl::Ftlx::supported) return;
    if (Ftl::Ftlx::apple) {
        settle_apple(o);
        if (d.none) Ftl::fatal("-nostdlib needs Linux: on macOS every program and library is linked with libSystem");
        d.system |= d.shared || link_args.export_all || Ftl::Ftlx::other_std || (o.compile_only && link_args.object_code);
        if (d.shared && d.soname.empty()) d.soname = o.output_set ? o.output : "a.out";
    }
    // (as with gcc, where -nostdlib is the link's: a .o file is made for the system's C library and its headers)
    if (Ftl::target_os_linux && d.none && o.compile_only && link_args.object_code) d.none = false, d.system = true;
    if (Ftl::Ftlx::windows) {
        // (an .obj file: Microsoft's linker adds the C library)
        const bool unit = o.compile_only && link_args.object_code;
        if (unit) d.names_c_library = !d.none, link_args.microsoft = d.system || (!d.none && std::getenv("INCLUDE")), d.system = true, d.none = false;
        if ((d.system && !unit) || link_args.std || link_args.tables || Ftl::Ftlx::itanium || link_args.own_abi || link_args.export_all)
            Ftl::fatal("on Windows the interop plugin has -c -fobject-code and -shared -nostdlib, and takes DLLs; not this option");
        if (d.shared && !d.none && !o.compile_only) Ftl::fatal("-shared on Windows needs -nostdlib for now");
        if (d.none || d.system) microsoft_types(o);
        if (link_args.microsoft) microsoft_headers(o);
    }
    if (Ftl::Ftlx::other_std && !Ftl::Ftlx::apple) gnu_std(o);
    if (d.system && !Ftl::Ftlx::own_runtime) system_headers(o);
    if (o.compile_only || o.preprocess || o.syntax_only) {
        if (Ftl::Ftlx::apple && d.system) apple_system(o);
        // (as gcc does: libraries and -shared matter when linking)
        d.shared = false;
        if (o.compile_only && link_args.object_code) return unit_mode(o);
        return;
    }
    settle_own(d);
    for (const auto& [f, place] : link_args.files) read_library(f), foreign_place(place);
    find_libraries(o);
    if (Ftl::Ftlx::apple) {
        d.system |= !d.libs.empty();  // (with other files the C library is always the system's)
        if (d.system) apple_system(o);
    }
    if (d.none) {
        // (-lgcc is usual here: its functions are built in)
        std::erase_if(o.libs, [](const auto& l) { return l.second == "gcc"; });
        if (d.system) Ftl::fatal("-nostdlib and --libc=system exclude each other");
        if (!d.libs.empty() || !o.libs.empty()) Ftl::fatal("-nostdlib: linking libraries is not supported");
        if (o.link.pie && !d.shared) Ftl::fatal("-nostdlib: -pie is not supported");
        o.link.fn_addresses = true;
        o.reactor = true;  // (FTLC's word for: main may be missing)
    }
    system_libraries(d);
    if (d.system && !Ftl::Ftlx::apple && !d.objects_of_others.empty()) {
        for (const char* dir : system_lib_dirs)
            if (String a = String(dir) + "/libc_nonshared.a"; d.objects_of_others_last.empty() && file_exists(a))
                d.objects_of_others_last.push_back(a);
        if (String a = libgcc(); !a.empty()) d.objects_of_others_last.push_back(a);
    }
    if (!d.objects_of_others.empty() && o.inputs.empty())
        o.inputs.push_back(no_source), o.input_langs.push_back(o.lang);
    d.export_all = link_args.export_all && (o.link.fn_addresses || d.active());
    set_switches(d);
    if (d.active()) o.link.fn_addresses = true;
    // (a library made from C++ exports this one)
    const String version = "@" + String(ftlc_public_version);
    const bool cxx_library = any_of(d.libs, [&](const auto& l) {
        if (l.defines.contains("__ftl_x_tls_init")) return true;
        if (!d.system) return false;
        for (const auto& [name, how] : l.defines)
            if (name.ends_with(version)) return true;  // (with the system's C library only C++ has such names)
        return false;
    });
    Ftl::Ftlx::class_tables =
        link_args.tables.value_or(!d.none && (d.shared || d.export_all || cxx_library)) || Ftl::Ftlx::itanium;
    if (Ftl::Ftlx::class_tables) o.link.fn_addresses = true;
    if (d.shared) o.link.pie = true;
    if (d.shared && !o.output_set) o.output = Ftl::Ftlx::windows ? "a.dll" : "a.out";
    if (Ftl::Ftlx::windows && d.shared && d.soname.empty()) d.soname = o.output.substr(o.output.find_last_of("/\\") + 1);
}

// The flags the program is compiled with, those of its .o files too. -fdlopen (FTLC's own way to the system's
// libraries: glibc's loader starts the program, function pointers stay numbers) isn't mixed with ours.
void check_flags(const LinkFlags& l) {
    Ftl::Ftlx::fn_addresses = l.fn_addresses;
    Ftl::Plugin::shared.frame_rows = Ftl::Ftlx::windows && !l.debug;  // (shared/unwind.cpp)
    if (l.fn_addresses && !Ftl::Ftlx::supported)
        Ftl::fatal("-freal-function-pointers is supported on x86-64 and arm64 Linux and arm64 macOS only");
    if (!l.glibc_bridge) return;
    if (Ftl::Ftlx::dynamic_image || Ftl::Ftlx::dyn.none || Ftl::Ftlx::class_tables)
        Ftl::fatal(
            "-fdlopen can't be used with -shared, shared libraries, --libc=system or -nostdlib (a program linked with a shared library has dlopen without it)");
    if (l.fn_addresses) Ftl::fatal("-fdlopen can't be used with -freal-function-pointers");
}

}
