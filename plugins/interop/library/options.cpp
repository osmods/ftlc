// -stdlib=libstdc++: where g++'s headers and libraries are.

// gcc's own directory, /usr/lib/gcc/TRIPLE/VERSION: Debian has x86_64-linux-gnu there, Fedora x86_64-redhat-linux, Arch
// x86_64-pc-linux-gnu, SUSE x86_64-suse-linux in /usr/lib64; for ARM64 they begin with aarch64.
struct GccPlace {
    String dir, triple, version;  // (all empty: none found)
};
Vec<String> entries_of(const String& path) {
    Vec<String> r;
    if (DIR* d = opendir(path.c_str())) {
        while (const dirent* e = readdir(d))
            if (e->d_name[0] != '.') r.push_back(e->d_name);
        closedir(d);
    }
    return r;
}
// "15.2.1" as numbers, to compare.
Vec<int> version_parts(StringView s) {
    Vec<int> r;
    for (StringView part : Ftl::split(s, '.')) r.push_back(std::atoi(String(part).c_str()));
    return r;
}
// The gcc whose version begins with WANTED ("15"; Debian's g++ is a link to g++-15), else the newest. Compilers for
// something else than glibc are left out.
GccPlace find_gcc(const String& wanted) {
    GccPlace best;
    bool fits = false;
    for (const char* base : {"/usr/lib/gcc", "/usr/lib64/gcc"})
        for (const String& triple : entries_of(base)) {
            if (!triple.starts_with(Ftl::Ftlx::arm64 ? "aarch64-" : "x86_64-") || !triple.contains("linux")
                || triple.contains("musl") || triple.contains("x32") || triple.contains("android"))
                continue;
            for (const String& version : entries_of(String(base) + "/" + triple)) {
                const String dir = String(base) + "/" + triple + "/" + version;
                if (std::atoi(version.c_str()) <= 0 || !file_exists(dir + "/libgcc.a")) continue;
                const bool fit = !wanted.empty() && (version == wanted || version.starts_with(wanted + "."));
                if (!best.dir.empty() && (fit != fits ? fits : version_parts(version) <= version_parts(best.version)))
                    continue;
                best = {dir, triple, version}, fits = fit;
            }
        }
    return best;
}
String libgcc() {
    const GccPlace gcc = find_gcc("");
    return gcc.dir.empty() ? String() : gcc.dir + "/libgcc.a";
}
// The first of DIRS with FILE in it, or empty.
String dir_with(const char* file, InitList<String> dirs) {
    for (const String& d : dirs)
        if (file_exists(d + "/" + file)) return d;
    return {};
}

// -stdlib=libstdc++ without -std=c++NN: what g++ has in its own dialects only, and its library asks for
// (std::is_integral<__int128> and the like).
const char* const gnu_mode_macros =
    "#define __GLIBCXX_TYPE_INT_N_0 __int128\n#define __GLIBCXX_BITSIZE_INT_N_0 128\n#define linux 1\n#define unix 1\n";
const char* const gnu_source_macro = "#define _GNU_SOURCE 1\n";
// What both of the other C++ libraries need: their classes and names, on top of the system's C library.
void other_std_modes() {
    if (const i64 y = Ftl::Ftlx::cxx_year)
        Ftl::Ftlx::cxx_standard = y < 2014 ? 201103
            : y < 2017                     ? 201402
            : y < 2020                     ? 201703
            : y < 2023                     ? 202002
            : y < 2026                     ? 202302
                                           : 202400;
    if (link_args.own_abi)
        Ftl::fatal("-fabi=ftlc: the C++ library used here, %s, needs -fabi=gnu%s", Ftl::Ftlx::apple ? "libc++" : "libstdc++",
            Ftl::Ftlx::apple ? " (-stdlib=ftlc takes FTLC's)" : "");
    Ftl::Ftlx::itanium = Ftl::Ftlx::dyn.system = true;
}
bool has_cxx(const Options& o) {
    bool cxx = o.inputs.empty();
    for (usize k = 0; k < o.inputs.size(); ++k) {
        const StringView in = o.inputs[k];
        cxx |= o.input_langs[k] == Options::Lang::ByExtension
                   ? !in.ends_with(".c") && !in.ends_with(".i") && !in.ends_with(".h") && !is_object_path(in)
                   : o.input_langs[k] == Options::Lang::Cxx;
    }
    return cxx;
}
// macOS: what of the system a program that is linked with other files is compiled with: Apple's headers, and for C++
// clang's library, libc++, unless -stdlib=ftlc says otherwise.
void apple_system(Options& o) {
    Ftl::Ftlx::other_std = link_args.std.value_or(has_cxx(o));
    if (Ftl::Ftlx::other_std) {
        other_std_modes();
        link_args.cxx_dirs = {sdk() + "/usr/include/c++/v1"};
        if (has_cxx(o)) o.system_dirs.push_back(link_args.cxx_dirs[0]);
    }
    system_headers(o);
}
// -stdlib=libstdc++: g++'s headers and libraries, of the gcc that g++ is (its .o files are meant to fit), else of the
// newest.
void gnu_std(Options& o) {
    other_std_modes();
    const String real = canonical_path("/usr/bin/g++");
    const GccPlace gcc = find_gcc(real.contains("g++-") ? real.substr(real.rfind('-') + 1) : String());
    if (gcc.dir.empty()) Ftl::fatal("-stdlib=libstdc++: no gcc found in /usr/lib/gcc or /usr/lib64/gcc");
    const int major = std::atoi(gcc.version.c_str());
    // (the last: Gentoo)
    const String headers = dir_with("vector",
        {"/usr/include/c++/" + gcc.version, "/usr/include/c++/" + std::to_string(major),
            gcc.dir + "/include/g++-v" + std::to_string(major)});
    if (headers.empty())
        Ftl::fatal("-stdlib=libstdc++: gcc %s has no C++ headers in /usr/include/c++/%s", gcc.version.c_str(),
            gcc.version.c_str());
    // What depends on the target: Debian has it beside the C library's headers, the others inside.
    const String target = dir_with("bits/c++config.h",
        {"/usr/include/" + gcc.triple
                + headers.substr(headers.rfind("/c++/") == String::npos ? headers.size() : headers.rfind("/c++/")),
            headers + "/" + gcc.triple});
    if (target.empty())
        Ftl::fatal("-stdlib=libstdc++: no bits/c++config.h for %s in %s", gcc.triple.c_str(), headers.c_str());
    if (major >= 16) Ftl::Ftlx::std_unordered = -128;
    link_args.cxx_dirs = {headers, target, headers + "/backward", gcc.dir + "/include", "/usr/local/include"};
    if (const String own = "/usr/include/" + gcc.triple; file_exists(own + "/bits/types.h"))
        link_args.cxx_dirs.push_back(own);
    link_args.cxx_dirs.push_back("/usr/include");
    if (!has_cxx(o)) return;
    for (const String& d : link_args.cxx_dirs) o.system_dirs.push_back(d);
    o.predefs += gnu_source_macro;
}
// A C file beside C++ files: without what is only for those.
void c_unit(Vec<String>& dirs, String& predefs) {
    for (const String& d : link_args.cxx_dirs) std::erase(dirs, d);
    if (const usize at = predefs.find(gnu_source_macro); at != String::npos)
        predefs.erase(at, StringView(gnu_source_macro).size());
}

// The macros and directories of one file.
void std_unit(bool cxx, bool strict, Vec<String>* dirs, String& predefs) {
    if (cxx && !strict && !Ftl::Ftlx::apple) predefs.insert(0, gnu_mode_macros);
    // What every C++ file has without a header; here they are the library's.
    if (cxx && Ftl::Plugin::library.new_outside)
        predefs += "void* operator new(__SIZE_TYPE__); void* operator new[](__SIZE_TYPE__); void operator delete(void*) "
                   "noexcept; void operator delete[](void*) noexcept; void operator delete(void*, __SIZE_TYPE__) noexcept; "
                   "void operator delete[](void*, __SIZE_TYPE__) noexcept;\n";
    if (!cxx && dirs) c_unit(*dirs, predefs);
}

// The options of this file: true if A was one.
bool std_option([[maybe_unused]] Options& o, StringView a) {
    const char* const other = Ftl::Ftlx::apple ? "-stdlib=libc++" : "-stdlib=libstdc++";
    if (a == other || a == "-stdlib=ftlc") return link_args.std = Ftl::Ftlx::other_std = a == other, true;
    if (a.starts_with("-stdlib=")) Ftl::fatal("%s: the choices are -stdlib=ftlc and %s", a.data(), other);
    return false;
}
