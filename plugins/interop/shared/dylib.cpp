// macOS: reading shared libraries (.dylib), and the SDK's text files that stand for the system's (.tbd: on a Mac those
// libraries exist only in the loader's cache). Symbols have a '_' in front there, and none in the plugin.

static void define_symbol(Ftl::Ftlx::Library& lib, StringView s, bool weak) {
    if (!s.starts_with('_')) return;
    lib.defines[String(s.substr(1))];
    if (weak) lib.weak.insert(String(s.substr(1)));
}

// What a program for arm64 finds in a file for several processors: its part.

// The symbols of a Mach-O library. Returns what is wrong.
String read_mach(StringView f, Ftl::Ftlx::Library& lib) {
    f = Ftl::Ftlx::mach_arm64(f);
    if (f.size() < 32 || Ftl::get_le<u32>(f, 0) != 0xfeedfacf || Ftl::get_le<u32>(f, 4) != 0x0100000c)
        return "not an arm64 Mach-O library";
    if (Ftl::get_le<u32>(f, 12) != 6) return "it is no library";
    const u32 n = Ftl::get_le<u32>(f, 16);
    usize at = 32;
    for (u32 k = 0; k < n; ++k) {
        if (at + 8 > f.size()) return "damaged load commands";
        const u32 cmd = Ftl::get_le<u32>(f, at), size = Ftl::get_le<u32>(f, at + 4);
        if (size < 8 || size > f.size() - at) return "damaged load commands";
        const StringView c = f.substr(at, size);
        at += size;
        if (cmd == 0xd && size > 24) {  // its name
            const StringView name = c.substr(min<usize>(Ftl::get_le<u32>(c, 8), size));
            lib.soname = String(name.substr(0, name.find('\0')));
        }
        if (cmd != 2 || size < 24) continue;  // the symbols
        const u64 syms = Ftl::get_le<u32>(c, 8), count = Ftl::get_le<u32>(c, 12), strs = Ftl::get_le<u32>(c, 16),
                  strs_size = Ftl::get_le<u32>(c, 20);
        if (syms > f.size() || count * 16 > f.size() - syms || strs > f.size() || strs_size > f.size() - strs)
            return "damaged symbol table";
        for (u64 s = syms; s < syms + count * 16; s += 16) {
            const u8 type = u8(f[s + 4]);
            const u64 name = Ftl::get_le<u32>(f, s);
            if (type & 0xe0 || !(type & 1) || type & 0x10 || name >= strs_size) continue;  // (for debuggers, or its own)
            const StringView rest = f.substr(strs + name, strs_size - name), text = rest.substr(0, rest.find('\0'));
            if (type & 0x0e) define_symbol(lib, text, f[s + 6] & 0x80);
            // (looked up in all files when it is loaded: -undefined dynamic_lookup)
            else if (u8(f[s + 7]) == 0xfe && text.starts_with('_')) lib.needs.push_back(String(text.substr(1)));
        }
    }
    return lib.soname.empty() ? "it has no name (LC_ID_DYLIB)" : "";
}

// The same of a .tbd file, version 4. Other libraries that it stands for as well follow in the same form.
String read_tbd(StringView f, Ftl::Ftlx::Library& lib) {
    if (!f.starts_with("--- !tapi-tbd\n") || !f.contains("tbd-version:     4")) return "no .tbd file of version 4";
    bool names = false, weak = false, arm = false;
    for (usize at = 0; at < f.size();) {
        const usize colon = f.find(':', at), line = f.rfind('\n', colon) + 1;
        if (colon == StringView::npos) break;
        StringView key = f.substr(line, colon - line);
        key.remove_prefix(min(key.find_first_not_of(" -"), key.size()));
        const usize value = min(f.find_first_not_of(" \n", colon + 1), f.size());
        at = value;
        if (value < f.size() && f[value] == '[') {
            at = min(f.find(']', value), f.size());
            StringView list = f.substr(value + 1, at - value - 1);
            names = key == "symbols" || key == "weak-symbols" || key == "thread-local-symbols";
            weak = key == "weak-symbols";
            if (key == "targets") arm = list.contains("arm64-macos") || list.contains("arm64e-macos");
            while (names && arm && !list.empty()) {
                list.remove_prefix(min(list.find_first_not_of(" ,\n'\""), list.size()));
                const usize n = min(list.find_first_of(" ,\n'\""), list.size());
                define_symbol(lib, list.substr(0, n), weak), list.remove_prefix(n);
            }
        } else {
            at = min(f.find('\n', value), f.size());
            if (key == "install-name" && lib.soname.empty()) {
                StringView name = f.substr(value, at - value);
                while (!name.empty() && StringView(" '\"").contains(name[0])) name.remove_prefix(1);
                while (!name.empty() && StringView(" '\"").contains(name.back())) name.remove_suffix(1);
                lib.soname = String(name);
            }
        }
    }
    return lib.soname.empty() ? "it has no install-name" : "";
}

void read_dylib(const String& path) {
    for (const Ftl::Ftlx::Library& l : Ftl::Ftlx::dyn.libs)
        if (l.path == path) return;
    String f;
    if (!Ftl::read_regular_file(path, f)) Ftl::fatal("cannot read '%s'", path.c_str());
    Ftl::Ftlx::Library lib;
    lib.path = path;
    const String why = f.starts_with("---") || path.ends_with(".tbd") ? read_tbd(f, lib) : read_mach(f, lib);
    if (!why.empty()) Ftl::fatal("'%s': %s", path.c_str(), why.c_str());
    Ftl::Ftlx::dyn.libs.push_back(std::move(lib));
}

// Apple's SDK: the system's headers and libraries, as clang uses them.
const String& sdk(bool needed = true) {
    static const String found = [] {
        const char* named = std::getenv("SDKROOT");
        for (const char* dir : {named ? named : "", "/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk",
                 "/Applications/Xcode.app/Contents/Developer/Platforms/MacOSX.platform/Developer/SDKs/MacOSX.sdk"})
            if (*dir && file_exists(String(dir) + "/usr/lib/libSystem.tbd")) return String(dir);
        return String();
    }();
    if (needed && found.empty())
        Ftl::fatal("Apple's SDK is needed to link with other files, and isn't installed: xcode-select --install");
    return found;
}
void system_dylib() {
    read_dylib(sdk() + "/usr/lib/libSystem.tbd");
    Ftl::Ftlx::dyn.libs.back().of_the_system = true;
    if (Ftl::Ftlx::other_std) read_dylib(sdk() + "/usr/lib/libc++.tbd");
}
// What of the system a file is compiled with.
void system_headers(Options& o) {
    o.system_dirs.push_back(sdk() + "/usr/include");
    o.predefs += "#define __LITTLE_ENDIAN__ 1\n";
}
