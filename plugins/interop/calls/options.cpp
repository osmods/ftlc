// --libc=system and --own: the system's libraries.

// --own: the memory functions only work together.
void settle_own(Ftl::Ftlx::Dynamic& d) {
    if (d.own.empty()) return;
    if (!d.system) Ftl::fatal("--own needs --libc=system: without it all functions are ftlc's own");
    d.own_memory = d.own.erase("memory");
    String named;
    for (const char* n : Ftl::Ftlx::memory_names)
        if (d.own.erase(n) && !d.own_memory) named += (named.empty() ? "" : ", ") + String(n);
    if (!named.empty()) {
        std::fprintf(stderr,
            "ftlc: warning: --own=%s: malloc, free, realloc and the like only work together; using --own=memory\n",
            named.c_str());
        d.own_memory = true;
    }
    if (d.own_memory && Ftl::Ftlx::apple)
        Ftl::fatal("--own=memory needs Linux: macOS's libraries keep their own malloc, and programs free what they return");
    if (d.own_memory && d.shared)
        Ftl::fatal("--own=memory is for programs: a library uses the allocator of the program it is loaded into");
}

// The system's headers, which are its C library's: what they declare is the system's.
void system_headers(Options& o) {
    Vec<String>& dirs = link_args.c_dirs;
    if (Ftl::Ftlx::apple) {
        dirs = {sdk() + "/usr/include"};
        o.predefs += "#define __LITTLE_ENDIAN__ 1\n";
        return o.system_dirs.push_back(dirs[0]), o.system_dirs.push_back(sdk() + "/System/Library/Frameworks");
    }
    const String root = "/usr/include", target = root + "/" + Ftl::Ftlx::machine_dir;
    if (!file_exists(root + "/features.h"))
        Ftl::fatal("--libc=system: the C library's headers are not installed (there is no %s/features.h)", root.c_str());
    dirs = {root};
    if (file_exists(target + "/bits/types.h")) dirs.insert(dirs.begin(), target);  // (Debian's place for some)
    o.system_dirs.insert(o.system_dirs.end(), dirs.begin(), dirs.end());
}
// What gcc and g++ have in every file, and the system's headers need.
void system_unit(bool cxx, String& predefs) {
    predefs += "typedef int __ftlx_system_headers;\n";  // (for one_c_library)
    if (cxx && link_args.microsoft)
        predefs += "#define _MSVC_LANG __cplusplus\n#define _WCHAR_T_DEFINED 1\n#define _NATIVE_WCHAR_T_DEFINED 1\n"
                   "#define _CPPUNWIND 1\n#define _CPPRTTI 1\n";
    if (Ftl::Ftlx::own_runtime) return;
    if (cxx) predefs += "#define _GNU_SOURCE 1\n";
    // (of the compiler's <stdarg.h>; g++'s library includes that first)
    if (!cxx || !Ftl::Ftlx::other_std) predefs += "#define __gnuc_va_list __builtin_va_list\n";
    // (types of <math.h>, in declarations only)
    if (Ftl::Ftlx::arm64)
        predefs += "#define __Float32x4_t __attribute__((__vector_size__(16))) float\n"
                   "#define __Float64x2_t __attribute__((__vector_size__(16))) double\n"
                   "#define __SVFloat32_t struct __ftlx_sve_f32\n#define __SVFloat64_t struct __ftlx_sve_f64\n"
                   "#define __SVBool_t struct __ftlx_sve_bool\n";
}
// All files of a program have one C library: a jmp_buf or a FILE of FTLC's is another one than the system's. A .o file
// has its source and the directories it was compiled with.
void one_c_library(const Ftl::LexResult& lx) {
    // FTLC's headers describe FTLC's library: another stderr, errno and struct tm than Microsoft's.
    static constexpr StringView no_library[] = {"float.h", "iso646.h", "limits.h", "stdalign.h", "stdarg.h", "stdatomic.h", "stdbool.h",
                                                "stddef.h", "stdint.h", "stdnoreturn.h"};
    if (Ftl::Ftlx::windows && Ftl::Ftlx::dyn.unit)
        for (const String& h : lx.includes)
            if (!std::ranges::contains(no_library, h) && !h.ends_with("intrin.h") && !(link_args.microsoft && h == "tgmath.h") && Ftl::builtin_header(h, false))
                Ftl::fatal("-nostdlib on Windows: <%s> is for FTLC's C library: declare the functions you use yourself, as in "
                           "int printf(const char*, ...);", h.c_str());
    if (!Ftl::Ftlx::dyn.system) {
        if (Ftl::interner().find("__ftlx_system_headers") >= 0)
            Ftl::fatal("a .o file here was compiled with --libc=system: link with --libc=system too");
        return;
    }
    if (Ftl::Ftlx::own_runtime && !Ftl::Ftlx::other_std)
        for (const String& h : lx.includes)
            if (h == "cerrno" || h == "cfenv" || h == "clocale" || h == "csignal")
                Ftl::fatal("-stdlib=ftlc: the numbers in FTLC's <%s> are Linux's, and the system has others: include <%s.h>",
                           h.c_str(), h.c_str() + 1);
    for (const String& h : lx.includes)
        if (h.ends_with(".h") && h != "limits.h" && h != "tgmath.h" && !h.ends_with("intrin.h")  // (the compiler's in both cases)
            && any_of(link_args.c_dirs, [&](const String& d) { return file_exists(d + "/" + h); }))
            Ftl::fatal("a .o file here was compiled with FTLC's <%s>, and this program is linked with the system's C library: "
                       "compile it with --libc=system too", h.c_str());
}

void system_libraries(Ftl::Ftlx::Dynamic& d) {
    if (Ftl::Ftlx::windows) return;  // (Microsoft's linker adds them)
    if (Ftl::Ftlx::apple) return d.system ? system_dylib() : void();
    if (d.system)
        for (const char* name : {"libc.so.6", "libm.so.6", Ftl::Ftlx::loader_name}) {
            usize before = d.libs.size();
            for (const char* dir : system_lib_dirs)
                if (String so = String(dir) + "/" + name; file_exists(so)) {
                    read_library(so);
                    break;
                }
            if (d.libs.size() == before) Ftl::fatal("--libc=system: cannot find %s", name);
            d.libs.back().as_needed = d.libs.back().soname != "libc.so.6";
        }
    // As g++ does: its library, if something of it is used (-fabi=gnu: dynamic_cast, what type_info begins with).
    if (d.system && Ftl::Ftlx::itanium)
        for (const char* name : {"libstdc++.so.6", "libgcc_s.so.1"}) {
            if (std::ranges::any_of(d.libs, [&](const Ftl::Ftlx::Library& l) { return l.soname == name; })) continue;
            const auto dir = std::ranges::find_if(
                system_lib_dirs, [&](const char* at) { return file_exists(String(at) + "/" + name); });
            if (dir == std::end(system_lib_dirs)) {
                if (Ftl::Ftlx::other_std) Ftl::fatal("-stdlib=libstdc++: cannot find %s", name);
                continue;
            }
            read_library(String(*dir) + "/" + name);
            d.libs.back().as_needed = true;
        }
}

// The options of this file: true if A was one.
bool libc_option([[maybe_unused]] Options& o, StringView a) {
    if (a == "--libc=system") return Ftl::Ftlx::dyn.system = true;
    if (a == "--libc=ftlc") return Ftl::Ftlx::dyn.system = false, true;
    if (a.starts_with("--libc=")) Ftl::fatal("'%s': the choices are system and ftlc", a.data());
    if (a.starts_with("--own=")) {
        for (StringView n : Ftl::split(a.substr(6), ','))
            if (!n.empty()) Ftl::Ftlx::dyn.own.insert(String(n));
        return true;
    }
    if (a == "-nostdlib") return Ftl::Ftlx::dyn.none = true;
    if (a == "-ffreestanding") return o.predefs += "#undef __STDC_HOSTED__\n#define __STDC_HOSTED__ 0\n", true;
    return false;
}
