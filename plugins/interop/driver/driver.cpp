#pragma once
// The command line and linking against shared libraries.
//   -freal-function-pointers  function pointers are code addresses
//   -shared                   write a shared library; -Wl,-soname,NAME  -Wl,-rpath,DIR
//   libX.so[.N], -lX          link against a shared library
//   -rdynamic                 with one of the above: export the program's functions and the C runtime's
#include "interop/shared/elf.cpp"

namespace {

constexpr const char* system_lib_dirs[] = {
    "/lib/x86_64-linux-gnu", "/usr/lib/x86_64-linux-gnu", "/lib64", "/usr/lib64", "/lib", "/usr/lib"};

struct LinkArgs {
    Vec<String> files;
    bool export_all = false;
};
LinkArgs link_args;

#include "interop/shared/libraries.cpp"

// Takes argv[i] (and what follows it) if it is one of ours.
bool interop_option(Options& o, int, char** argv, int& i) {
    if (!Ftl::target_os_linux) return false;
    const StringView a = argv[i];
    if (!a.starts_with("-")) {
        if (o.lang != Options::Lang::ByExtension || !is_library(argv[i])) return false;
        link_args.files.push_back(argv[i]);
        return true;
    }
    if (a == "-freal-function-pointers" || a == "-fno-real-function-pointers")
        return o.link.fn_addresses = a[2] == 'r', true;
    return dyn_option(o, a);
}

// After all options are known: finds -lX as libX.so and settles the mode.
void link_inputs(Options& o) {
    Ftl::Ftlx::Dynamic& d = Ftl::Ftlx::dyn;
    if (!Ftl::target_os_linux) return;
    if (o.compile_only || o.preprocess || o.syntax_only) {
        d.shared = false;  // (as gcc does: libraries and -shared matter when linking)
        return;
    }
    for (const String& f : link_args.files) read_library(f);
    find_libraries(o);
    d.export_all = link_args.export_all && (o.link.fn_addresses || d.active());
    if (d.active())
        o.link.fn_addresses = Ftl::Ftlx::dynamic_image = true,
        Ftl::Plugin::whole.image_headers = Ftl::Backend::header_count;
    if (d.shared) o.link.pie = true;
    if (d.shared && !o.output_set) o.output = "a.out";
}

// The flags the program is compiled with, those of its .o files too. -fdlopen (FTLC's own way to the system's
// libraries: glibc's loader starts the program, function pointers stay numbers) isn't mixed with ours.
void check_flags(const LinkFlags& l) {
    Ftl::Ftlx::fn_addresses = l.fn_addresses;
    if (l.fn_addresses && !Ftl::Ftlx::supported)
        Ftl::fatal("-freal-function-pointers is supported on x86-64 Linux only");
    if (!l.glibc_bridge) return;
    if (Ftl::Ftlx::dynamic_image)
        Ftl::fatal(
            "-fdlopen can't be used with -shared and shared libraries (a program linked with a shared library has dlopen without it)");
    if (l.fn_addresses) Ftl::fatal("-fdlopen can't be used with -freal-function-pointers");
}

}
