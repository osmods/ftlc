// Reading shared libraries and the linker scripts that name them.

// A shared library is known by its header, whatever its name. Something else named libX.so[.N] is a linker script, or
// an error.
bool is_library(const String& path) {
    if (Ftl::Ftlx::windows) return path.ends_with(".dll") || path.ends_with(".DLL");
    if (Ftl::Ftlx::apple) return path.ends_with(".dylib") || path.ends_with(".tbd");
    struct stat st;
    char head[18] = {};
    if (stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode))
        if (const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
            fd >= 0) {  // (not stdio: that reads all of a source file for these few bytes)
            const isize n = ::read(fd, head, sizeof head);
            ::close(fd);
            if (n == isize(sizeof head)
                && !std::memcmp(head,
                    "\x7f"
                    "ELF",
                    4)
                && head[16] == 3 && !head[17])
                return true;
        }
    StringView base = StringView(path).substr(path.rfind('/') + 1);
    return base.ends_with(".so") || base.contains(".so.");
}

// The commands of a linker script that names libraries, as /usr/lib/libm.so does: its files, and whether only
// AS_NEEDED. Returns what is wrong.
String read_script(StringView s, Vec<Pair<String, bool>>& found) {
    Vec<String> words;   // (, ) and names; commas are blanks, as for ld
    Vec<bool> quoted;
    while (!s.empty()) {
        if (s.starts_with("/*")) {
            const usize end = s.find("*/", 2);
            if (end == StringView::npos) return "a comment without end";
            s.remove_prefix(end + 2);
        } else if (std::isspace(u8(s[0])) || s[0] == ',' || s[0] == ';') {
            s.remove_prefix(1);
        } else if (s[0] == '(' || s[0] == ')') {
            words.push_back(String(s.substr(0, 1))), quoted.push_back(false), s.remove_prefix(1);
        } else if (s[0] == '"') {
            const usize end = s.find('"', 1);
            if (end == StringView::npos) return "a name without closing quote";
            words.push_back(String(s.substr(1, end - 1))), quoted.push_back(true), s.remove_prefix(end + 1);
        } else {
            usize n = 0;
            while (n < s.size() && !std::isspace(u8(s[n])) && !StringView("(),;\"").contains(s[n])) ++n;
            words.push_back(String(s.substr(0, n))), quoted.push_back(false), s.remove_prefix(n);
        }
    }
    if (words.empty()) return "it is empty";
    auto is = [&](usize k, StringView what) { return k < words.size() && !quoted[k] && words[k] == what; };
    for (usize k = 0; k < words.size();) {
        const String command = words[k++];
        const bool files = command == "GROUP" || command == "INPUT";
        if (!files && command != "OUTPUT_FORMAT" && command != "OUTPUT_ARCH" && command != "TARGET")
            return "'" + command + "' is no linker script command FTLC knows";
        if (!is(k++, "(")) return "'(' expected after " + command;
        int depth = 1, needed = 0;  // needed: the depth AS_NEEDED( began at
        for (; k < words.size() && depth; ++k) {
            if (is(k, ")")) {
                if (needed == depth--) needed = 0;
            } else if (is(k, "AS_NEEDED") && is(k + 1, "(")) {
                ++k, needed = ++depth;
            } else if (is(k, "(")) {
                return "'(' not expected in " + command;
            } else if (files) {
                found.push_back({words[k], needed != 0});
            }
        }
        if (depth) return "')' expected after " + command;
    }
    return "";
}

bool runtime_library(StringView n);
#include "interop/shared/dylib.cpp"
#include "interop/shared/dll.cpp"

void read_library(const String& path) {
    if (Ftl::Ftlx::apple && is_library(path)) return read_dylib(path);
    for (const Ftl::Ftlx::Library& l : Ftl::Ftlx::dyn.libs)
        if (l.path == path) return;
    if (Ftl::Ftlx::windows && is_library(path)) return read_dll(path);
    if (is_object_path(path) && read_object(path)) return;
    String f;
    if (!Ftl::read_regular_file(path, f)) Ftl::fatal("cannot read '%s'", path.c_str());
    auto bad = [&](const char* why) { Ftl::fatal("'%s': %s", path.c_str(), why); };
    if (!f.starts_with("\x7f" "ELF")) {
        const String in = path.substr(0, path.rfind('/') + 1);
        const String other = String("not an ") + Ftl::Ftlx::machine + " ELF shared library";
        if (f.contains('\0')) bad(other.c_str());
        Vec<Pair<String, bool>> files;
        if (String why = read_script(f, files); !why.empty())
            bad(("neither an ELF shared library nor a linker script: " + why).c_str());
        for (const auto& [name, as_needed] : files) {
            if (StringView(name).substr(name.rfind('/') + 1) == "libc_nonshared.a")
                continue;  // (glibc's: its functions are in FTLC's runtime)
            String file = name.starts_with('/') || !file_exists(in + name) ? name : in + name;
            if (name.starts_with("-l")) {
                file.clear();
                Vec<String> dirs{in};
                for (const char* d : system_lib_dirs) dirs.push_back(String(d) + "/");
                for (const String& d : dirs)
                    if (file.empty() && file_exists(d + "lib" + name.substr(2) + ".so"))
                        file = d + "lib" + name.substr(2) + ".so";
                if (file.empty()) bad(("cannot find " + name).c_str());
            }
            const usize before = Ftl::Ftlx::dyn.libs.size();
            read_library(file);
            for (usize k = before; as_needed && k < Ftl::Ftlx::dyn.libs.size(); ++k)
                Ftl::Ftlx::dyn.libs[k].as_needed = true;
        }
        return;
    }
    if (f.size() < 64
        || !f.starts_with("\x7f"
                          "ELF\x02\x01")
        || Ftl::get_le<u16>(f, 16) != 3 || Ftl::get_le<u16>(f, 18) != Ftl::Ftlx::elf_machine)
        bad((String("not an ") + Ftl::Ftlx::machine + " ELF shared library").c_str());
    Ftl::Ftlx::Library lib;
    lib.path = path, lib.soname = path.contains('/') ? path : String("./") + path;
    lib.of_the_system = runtime_library(":" + path.substr(path.rfind('/') + 1));
    const u64 table = Ftl::get_le<u64>(f, 40);
    const u32 n = Ftl::get_le<u16>(f, 60);
    if (!n || table > f.size() || u64{n} * 64 > f.size() - table)
        bad("it has no section headers: cannot link against it");
    struct Section {
        u32 type, link;
        u64 off, size;
    };
    auto section = [&](u32 k) {
        usize at = table + u64{k} * 64;
        Section s{Ftl::get_le<u32>(f, at + 4), Ftl::get_le<u32>(f, at + 40), Ftl::get_le<u64>(f, at + 24),
            Ftl::get_le<u64>(f, at + 32)};
        if (s.type != 8 && (s.off > f.size() || s.size > f.size() - s.off)) bad("damaged section headers");
        return s;
    };
    auto text = [&](const Section& strs, u64 at) {
        if (at >= strs.size) bad("damaged string table");
        return StringView(f.c_str() + strs.off + at);
    };
    // Symbol versions: a number per symbol, and the names of the numbers.
    u64 versions = 0, versions_size = 0;
    UnorderedMap<u32, String> version_name;
    for (u32 k = 1; k < n; ++k) {
        Section s = section(k);
        if (s.type == 0x6fffffff) versions = s.off, versions_size = s.size;
        if (s.type != 0x6ffffffd || s.link >= n) continue;
        Section strs = section(s.link);
        for (u64 at = 0; at + 20 <= s.size;) {
            const u64 d = s.off + at;
            const u64 aux = at + Ftl::get_le<u32>(f, d + 12), next = Ftl::get_le<u32>(f, d + 16);
            if (aux + 8 > s.size) bad("damaged version table");
            if (!(Ftl::get_le<u16>(f, d + 2) & 1))
                version_name[Ftl::get_le<u16>(f, d + 4)] = String(text(strs, Ftl::get_le<u32>(f, s.off + aux)));
            if (!next) break;
            at += next;
        }
    }
    for (u32 k = 1; k < n; ++k) {
        Section s = section(k);
        if ((s.type != 11 && s.type != 6) || s.link >= n) continue;
        Section strs = section(s.link);
        if (s.type == 6) {
            for (u64 at = s.off; at + 16 <= s.off + s.size; at += 16)
                if (Ftl::get_le<u64>(f, at) == 0x6ffffffb && Ftl::get_le<u64>(f, at + 8) >> 27 & 1)
                    bad("it is a program, not a library");
                else if (Ftl::get_le<u64>(f, at) == 14) lib.soname = String(text(strs, Ftl::get_le<u64>(f, at + 8)));
            continue;
        }
        for (u64 at = s.off + 24; at + 24 <= s.off + s.size; at += 24) {
            u8 bind = u8(f[at + 4]) >> 4;
            StringView name = text(strs, Ftl::get_le<u32>(f, at));
            if (!bind || name.empty()) continue;
            if (!Ftl::get_le<u16>(f, at + 6)) {
                lib.needs.push_back(String(name));
                continue;
            }
            const u64 v = (at - s.off) / 24 * 2;
            const u16 version = v + 2 <= versions_size ? Ftl::get_le<u16>(f, versions + v) : u16{1};
            if (version & 0x8000) continue;  // (an old version, kept for old programs)
            auto it = version_name.find(version);
            if (it != version_name.end() && it->second == "GLIBC_PRIVATE") continue;
            lib.defines[String(name)] = it == version_name.end() ? String() : it->second;
            if ((u8(f[at + 4]) & 15) == 1)
                lib.data[String(name)] = {Ftl::get_le<u64>(f, at + 8), Ftl::get_le<u64>(f, at + 16)};
        }
    }
    Ftl::Ftlx::dyn.libs.push_back(std::move(lib));
}

// The build cache: what is linked was read before anything is recorded, so it is part of the key.
void key_libraries(Ftl::Hasher& h) {
    for (const Ftl::Ftlx::Library& l : Ftl::Ftlx::dyn.libs)
        if (!l.object) h.field(l.path).field(Ftl::Track::stat_sig(l.path.c_str(), false));
    for (const Ftl::Ftlx::ForeignObject& o : Ftl::Ftlx::dyn.objects_of_others) h.field(o.path).field(o.bytes);
}

// macOS: what clang takes beside -Wl, for a library: -install_name NAME, -current_version 1.2.3 ... True if A was one.
bool dylib_value(StringView a, StringView value) {
    auto& d = Ftl::Ftlx::dyn;
    if (a == "-install_name") return d.soname = String(value), true;
    if (a == "-current_version" || a == "-compatibility_version") {
        const u32 v = mach_version(value);
        if (v == ~0u) Ftl::fatal("%s %s: a version is X.Y.Z", a.data(), value.data());
        return (a == "-current_version" ? d.version : d.compatible) = v, true;
    }
    if (a != "-undefined") return false;
    if (value != "dynamic_lookup") Ftl::fatal("-undefined %s: only dynamic_lookup is supported", value.data());
    return true;  // (what no file has is looked up in all of them anyway)
}
bool dylib_option(int argc, char** argv, int& i) {
    if (!Ftl::Ftlx::apple) return false;
    if (argv[i] == StringView("-bundle")) return Ftl::Ftlx::dyn.shared = Ftl::Ftlx::dyn.bundle = true;
    return i + 1 < argc && dylib_value(argv[i], argv[i + 1]) && ++i;
}

// The options of this file: true if A was one.
bool dyn_option([[maybe_unused]] Options& o, StringView a) {
    if (a == "-shared" || (Ftl::Ftlx::apple && a == "-dynamiclib")) return Ftl::Ftlx::dyn.shared = true;
    if (a.starts_with("-fvisibility="))
        return Ftl::Ftlx::dyn.hidden_default = a.ends_with("=hidden") || a.ends_with("=internal"), true;
    if (a == "-rdynamic") return link_args.export_all = true;
    if (a.starts_with("-Wl,")) {
        // These are read here and ignored by the rest.
        Vec<StringView> w = Ftl::split(a.substr(4), ',');
        for (usize k = 0; k < w.size(); ++k) {
            StringView s;
            auto value = [&](InitList<StringView> names) {
                for (StringView n : names) {
                    if (w[k] == n && k + 1 < w.size()) return s = w[++k], true;
                    if (w[k].starts_with(n) && w[k].size() > n.size() && w[k][n.size()] == '=')
                        return s = w[k].substr(n.size() + 1), true;
                }
                return false;
            };
            if (w[k] == "-E" || w[k] == "--export-dynamic" || w[k] == "-export_dynamic") link_args.export_all = true;
            else if (value({"-soname", "--soname", "-h", "-install_name"})) Ftl::Ftlx::dyn.soname = String(s);
            else if (Ftl::Ftlx::apple && value({"-undefined"})) dylib_value("-undefined", String(s));
            else if (Ftl::Ftlx::apple && value({"-current_version"})) dylib_value("-current_version", String(s));
            else if (Ftl::Ftlx::apple && value({"-compatibility_version"})) dylib_value("-compatibility_version", String(s));
            else if (value({"-rpath", "--rpath"})) {
                String& p = Ftl::Ftlx::dyn.runpath;
                if (!p.empty()) p += ':';
                p += s;
            }
        }
    }
    return false;
}

// Finds -lX as libX.so.
void find_libraries(Options& o) {
    const Ftl::Ftlx::Dynamic& d = Ftl::Ftlx::dyn;
    bool prefer = o.link.fn_addresses || d.shared || d.system || !d.libs.empty();
    Vec<String> dirs(o.lib_dirs.begin(), o.lib_dirs.end());
    if (Ftl::Ftlx::apple) {
        if (!sdk(false).empty()) dirs.push_back(sdk() + "/usr/lib");
        dirs.push_back("/usr/local/lib");
        Vec<String> places = apple_args.framework_dirs;
        if (!apple_args.frameworks.empty()) places.push_back(sdk() + "/System/Library/Frameworks");
        for (const String& name : apple_args.frameworks) {
            String found;
            for (const String& dir : places)
                for (const char* end : {".tbd", ""})
                    if (String f = dir + "/" + name + ".framework/" + name + end; found.empty() && file_exists(f)) found = f;
            if (found.empty()) Ftl::fatal("-framework %s: not found", name.c_str());
            read_dylib(found);
        }
    } else if (d.system) dirs.insert(dirs.end(), std::begin(system_lib_dirs), std::end(system_lib_dirs));
    for (usize k = 0; k < o.libs.size();) {
        const String name = o.libs[k].second;
        String found;
        if (d.system && runtime_library(name)) {
            o.libs.erase(o.libs.begin() + isize(k));
            continue;
        }
        if (Ftl::Ftlx::apple && runtime_library(name)) {  // (FTLC's own, if no other library is linked)
            ++k;
            continue;
        }
        for (const String& dir : dirs) {
            String so = dir + "/" + (name.starts_with(':') ? name.substr(1) : Ftl::Ftlx::windows ? name + ".dll" : "lib" + name + (Ftl::Ftlx::apple ? ".dylib" : ".so"));
            if (Ftl::Ftlx::apple && !file_exists(so)) so = dir + "/lib" + name + ".tbd";
            bool archive = !name.starts_with(':') && file_exists(dir + "/lib" + name + ".a");
            if (is_library(so) && file_exists(so) && (prefer || !archive)) found = so;
            if (const String a = dir + "/" + (name.starts_with(':') ? name.substr(1) : "lib" + name + ".a");
                found.empty() && is_foreign(a))
                found = a;
            if (!found.empty() || archive) break;
        }
        if (found.empty()) {
            ++k;
            continue;
        }
        read_library(found);
        o.libs.erase(o.libs.begin() + isize(k));
    }
}
