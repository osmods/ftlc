// ftlc-ext: command line and linking against shared libraries. Included in driver/main.cpp before parse_args.
//   -freal-function-pointers  function pointers are code addresses
// -fabi=gnu                 C++ classes as g++ and clang have them; -fabi=ftlc: FTLC's own, the
// default. The last one counts
//   -fclass-tables            C++ classes and exceptions as other files can use them (default with -shared, -rdynamic and C++ libraries)
//   -c -fobject-code          write machine code instead of source text
//   -shared                   write a shared library; -Wl,-soname,NAME  -Wl,-rpath,DIR
//   libX.so[.N], -lX          link against a shared library
//   -rdynamic                 with one of the above: export the program's functions and the C runtime's
//   -nostdlib                 no C library and no startup code: the program defines _start; also with -shared
//   -ffreestanding            __STDC_HOSTED__ is 0
//   --own=NAME,...            with --libc=system: these functions stay ftlc's; memory is malloc, free and all that go with them
//   --libc=system             the C library is the system's (glibc), for programs and with -shared; --libc=ftlc: ftlc's own

constexpr const char* ftlx_system_dirs[] = {"/lib/x86_64-linux-gnu", "/usr/lib/x86_64-linux-gnu", "/lib64", "/usr/lib64", "/lib", "/usr/lib"};


struct FtlxArgs {
    Vec<String> files;
    bool object_code = false;
    bool export_all = false;
    std::optional<bool> tables;
    Vec<String> cxx_dirs;  // -stdlib=libstdc++: where only C++ files look
    int argc = 0;
    char** argv = nullptr;
};
FtlxArgs ftlx_args;

#ifdef FTLC_EXT_FOREIGN
#include "ftlx/foreign/driver.inc"
#endif
#ifdef FTLC_EXT_DYNAMIC
#include "ftlx/dyn/driver.inc"
#endif
#ifdef FTLC_EXT_LIBC
#include "ftlx/libc/driver.inc"
#endif
#ifdef FTLC_EXT_LIBSTDCXX
#include "ftlx/stdcxx/driver.inc"
#endif
#ifdef FTLC_EXT_OBJECTS
#include "ftlx/objects/driver.inc"
#endif

// Takes argv[i] (and what follows it) if it is one of ours.
bool ftlx_option(Options& o, int argc, char** argv, int& i) {
    if (!Ftl::target_os_linux) return false;
    ftlx_args.argc = argc, ftlx_args.argv = argv;
#ifdef FTLC_EXT_FNPTR
    const StringView a = argv[i];
    if (!a.starts_with("-")) {
        if (o.lang != Options::Lang::ByExtension) return false;
        if (!(DYN_FN(ftlx_is_library(argv[i]) ||) FOR_FN(ftlx_is_foreign(argv[i]) ||) false)) return false;
        ftlx_args.files.push_back(argv[i]);
        return true;
    }
    if (a == "-freal-function-pointers" || a == "-fno-real-function-pointers") return o.link.real_fnptr = a[2] == 'r', true;
    DYN_NOTE(if (ftlx_dyn_option(o, a)) return true)
    SYS_NOTE(if (ftlx_libc_option(o, a)) return true)
#ifdef FTLC_EXT_CXX
    if (a == "-fclass-tables" || a == "-fno-class-tables") return ftlx_args.tables = a[2] == 'c', true;
#endif
#ifdef FTLC_EXT_GNU
    if (a == "-fabi=gnu" || a == "-fabi=ftlc") return Ftl::Ftlx::gnu = a.ends_with("gnu"), true;
    if (a.starts_with("-fabi=")) Ftl::fatal("%s: the choices are -fabi=ftlc (the default) and -fabi=gnu", a.data());
#endif
    STD_NOTE(if (ftlx_std_option(o, a)) return true)
    OBJ_NOTE(if (ftlx_object_option(o, a)) return true)
#endif
    return false;
}


// -fdlopen (upstream's own way to the system's libraries, 0.5.8: glibc's loader starts the program, function pointers stay numbers) isn't mixed
// with ours, and has no records and no copy.
void ftlx_with_fdlopen(const LinkFlags& l) {
    if (!l.glibc_bridge) return;
#ifdef FTLC_EXT_FNPTR
    const Ftl::Ftlx::Dynamic& d = Ftl::Ftlx::dyn;
    if (d.active() || d.none || Ftl::Ftlx::tables)
        Ftl::fatal("-fdlopen can't be used with ftlc-ext's -shared, shared libraries, --libc=system or -nostdlib (a program linked with a shared "
                   "library has dlopen without it)");
    if (l.real_fnptr) Ftl::fatal("-fdlopen can't be used with -freal-function-pointers");
#endif
}
#ifdef FTLC_EXT_FNPTR

// After all options are known: finds -lX as libX.so and settles the mode.
void ftlx_link_inputs(Options& o) {
    Ftl::Ftlx::Dynamic& d = Ftl::Ftlx::dyn;
    if (!Ftl::target_os_linux) return;
    STD_NOTE(if (Ftl::Ftlx::gnu_std) ftlx_gnu_std(o))
    if (o.compile_only || o.preprocess || o.syntax_only) {
        // (as gcc does: libraries and -shared matter when linking)
        d.shared = false;
        OBJ_NOTE(if (o.compile_only && ftlx_args.object_code) return ftlx_unit_mode(o))
        d.system = false;  // (the .o has the source: whose C library it is, the link says)
        return;
    }
    SYS_NOTE(ftlx_settle_own(d))
    DYN_NOTE(for (const String& f : ftlx_args.files) ftlx_read_library(f))
    DYN_NOTE(ftlx_find_libraries(o))
    if (d.none) {
        // (-lgcc is usual here: its functions are built in)
        std::erase_if(o.libs, [](const auto& l) { return l.second == "gcc"; });
        if (d.system) Ftl::fatal("-nostdlib and --libc=system exclude each other");
        if (!d.libs.empty() || !o.libs.empty()) Ftl::fatal("-nostdlib: linking libraries is not supported");
        if (o.link.pie && !d.shared) Ftl::fatal("-nostdlib: -pie is not supported");
        o.link.real_fnptr = true;
        o.reactor = true;  // (upstream's word for: main may be missing)
    }
    SYS_NOTE(ftlx_system_libraries(d))
#ifdef FTLC_EXT_FOREIGN
    if (d.system && !d.objects_of_others.empty()) {
        for (const char* dir : ftlx_system_dirs)
            if (String a = String(dir) + "/libc_nonshared.a"; d.objects_of_others_last.empty() && file_exists(a)) d.objects_of_others_last.push_back(a);
        if (String a = ftlx_libgcc(); !a.empty()) d.objects_of_others_last.push_back(a);
    }
#endif
    d.export_all = ftlx_args.export_all && (o.link.real_fnptr || d.active());
    if (d.active()) o.link.real_fnptr = true;
#ifdef FTLC_EXT_CXX
    // (a library made from C++ exports this one)
    const String version = "@" + String(ftlc_public_version);
    bool cxx_library = any_of(d.libs, [&](const auto& l) {
        if (l.defines.contains("__ftl_x_tls_init")) return true;
        if (!d.system) return false;
        for (const auto& [name, how] : l.defines)
            if (name.ends_with(version)) return true;  // (with the system's C library only C++ has such names)
        return false;
    });
    Ftl::Ftlx::tables = ftlx_args.tables.value_or(!d.none && (d.shared || d.export_all || cxx_library));
    if (Ftl::Ftlx::gnu) Ftl::Ftlx::tables = true;
    if (Ftl::Ftlx::tables) o.link.real_fnptr = true;
#endif
    if (d.shared) o.link.pie = true;
    if (d.shared && !o.output_set) o.output = "a.out";
}
#endif
