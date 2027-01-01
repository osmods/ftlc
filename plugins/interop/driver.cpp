#pragma once
// The command line and linking against shared libraries.
//   -freal-function-pointers  function pointers are code addresses
//   -shared                   write a shared library; -Wl,-soname,NAME  -Wl,-rpath,DIR
//   libX.so[.N], -lX          link against a shared library
//   --libc=system, --own=...  the system's C library, and what of it stays FTLC's; -nostdlib  none
//   -fclass-tables            C++ classes, exceptions and names across files (on where libraries need it)
//   -fabi=gnu                 classes and names as g++ and clang have them
//   -stdlib=libstdc++         g++'s C++ library, its headers and libraries
//   -c -fobject-code          .o files with machine code; .o and .a files of other compilers can be linked too
//   -rdynamic                 with one of the above: export the program's functions and the C runtime's
#include "interop/elf.cpp"

namespace {

constexpr const char* ftlx_system_dirs[] = {"/lib/x86_64-linux-gnu", "/usr/lib/x86_64-linux-gnu", "/lib64", "/usr/lib64", "/lib", "/usr/lib"};

struct FtlxArgs {
    Vec<Pair<String, usize>> files;  // and how many sources stand before it
    bool export_all = false, object_code = false;
    Optional<bool> tables;
    Vec<String> cxx_dirs;  // -stdlib=libstdc++: g++'s headers
};
FtlxArgs ftlx_args;

#include "interop/foreign_options.cpp"
#include "interop/libraries.cpp"
#include "interop/system_options.cpp"
#include "interop/std_options.cpp"

// What FTLC does differently when it links with other files.
void ftlx_switches(const Ftl::Ftlx::Dynamic& d) {
    Ftl::Plugin::other_malloc = d.system && !d.own_memory;  // the system's calloc knows which memory is zero already
    if (d.active()) Ftl::Plugin::dynamic_image = true, Ftl::Plugin::image_headers = Ftl::Backend::ftlx_headers;
}

#include "interop/object_options.cpp"

// Takes argv[i] (and what follows it) if it is one of ours.
bool ftlx_option(Options& o, int, char** argv, int& i) {
    if (!Ftl::target_os_linux) return false;
    const StringView a = argv[i];
    if (!a.starts_with("-")) {
        if (o.lang != Options::Lang::ByExtension || !(ftlx_is_library(argv[i]) || ftlx_is_foreign(argv[i]))) return false;
        ftlx_args.files.push_back({argv[i], o.inputs.size()});
        return true;
    }
    if (a == "-freal-function-pointers" || a == "-fno-real-function-pointers") return o.link.fn_addresses = a[2] == 'r', true;
    if (a == "-fclass-tables" || a == "-fno-class-tables") return ftlx_args.tables = a[2] == 'c', true;
    if (a == "-fabi=gnu" || a == "-fabi=ftlc") return Ftl::Plugin::itanium = a.ends_with("gnu"), true;
    if (a.starts_with("-fabi=")) Ftl::fatal("%s: the choices are -fabi=ftlc (the default) and -fabi=gnu", a.data());
    return ftlx_std_option(o, a) || ftlx_object_option(o, a) || ftlx_dyn_option(o, a) || ftlx_libc_option(o, a);
}

// After all options are known: finds -lX as libX.so and settles the mode.
void ftlx_link_inputs(Options& o) {
    Ftl::Ftlx::Dynamic& d = Ftl::Ftlx::dyn;
    if (!Ftl::target_os_linux) return;
    if (Ftl::Plugin::other_std) ftlx_gnu_std(o);
    if (o.compile_only || o.preprocess || o.syntax_only) {
        // (as gcc does: libraries and -shared matter when linking. The .o has the source: whose C library it is, the link says.)
        d.shared = false;
        if (o.compile_only && ftlx_args.object_code) return ftlx_unit_mode(o);
        d.system = false;
        return;
    }
    ftlx_settle_own(d);
    for (const auto& [f, place] : ftlx_args.files) ftlx_read_library(f), ftlx_placed(place);
    ftlx_find_libraries(o);
    if (d.none) {
        // (-lgcc is usual here: its functions are built in)
        std::erase_if(o.libs, [](const auto& l) { return l.second == "gcc"; });
        if (d.system) Ftl::fatal("-nostdlib and --libc=system exclude each other");
        if (!d.libs.empty() || !o.libs.empty()) Ftl::fatal("-nostdlib: linking libraries is not supported");
        if (o.link.pie && !d.shared) Ftl::fatal("-nostdlib: -pie is not supported");
        o.link.fn_addresses = true;
        o.reactor = true;  // (FTLC's word for: main may be missing)
    }
    ftlx_system_libraries(d);
    if (d.system && !d.objects_of_others.empty()) {
        for (const char* dir : ftlx_system_dirs)
            if (String a = String(dir) + "/libc_nonshared.a"; d.objects_of_others_last.empty() && file_exists(a)) d.objects_of_others_last.push_back(a);
        if (String a = ftlx_libgcc(); !a.empty()) d.objects_of_others_last.push_back(a);
    }
    if (!d.objects_of_others.empty() && o.inputs.empty()) o.inputs.push_back(ftlx_no_source), o.input_langs.push_back(o.lang);
    d.export_all = ftlx_args.export_all && (o.link.fn_addresses || d.active());
    ftlx_switches(d);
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
    Ftl::Plugin::class_tables = ftlx_args.tables.value_or(!d.none && (d.shared || d.export_all || cxx_library)) || Ftl::Plugin::itanium;
    if (Ftl::Plugin::class_tables) o.link.fn_addresses = true;
    if (d.shared) o.link.pie = true;
    if (d.shared && !o.output_set) o.output = "a.out";
}

// The flags the program is compiled with, those of its .o files too. -fdlopen (FTLC's own way to the system's libraries: glibc's loader starts
// the program, function pointers stay numbers) isn't mixed with ours.
void ftlx_flags(const LinkFlags& l) {
    Ftl::Plugin::fn_addresses = l.fn_addresses;
    if (l.fn_addresses && !Ftl::Ftlx::supported) Ftl::fatal("-freal-function-pointers is supported on x86-64 Linux only");
    if (!l.glibc_bridge) return;
    if (Ftl::Plugin::dynamic_image || Ftl::Ftlx::dyn.none || Ftl::Plugin::class_tables)
        Ftl::fatal("-fdlopen can't be used with -shared, shared libraries, --libc=system or -nostdlib (a program linked with a shared library has dlopen without it)");
    if (l.fn_addresses) Ftl::fatal("-fdlopen can't be used with -freal-function-pointers");
}

}
