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

void system_libraries(Ftl::Ftlx::Dynamic& d) {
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
