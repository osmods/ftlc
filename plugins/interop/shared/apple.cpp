#pragma once
// Apple's systems: which one the files are made for, and where its SDK with the headers and libraries is. clang's options
// -target, -isysroot, -mios-version-min= and the like say it, or $SDKROOT; else it is the Mac.

struct AppleSystem {
    u32 number;          // in Mach-O files, as MachImage::platform
    const char* sdk;     // what its SDK's name begins with
    const char* folder;  // in Xcode
    const char* target;  // of its libraries' .tbd files
};
constexpr AppleSystem apple_systems[] = {{1, "macosx", "MacOSX", "macos"}, {2, "iphoneos", "iPhoneOS", "ios"},
    {7, "iphonesimulator", "iPhoneSimulator", "ios-simulator"}};
const AppleSystem& apple_system_of(u32 number) {
    return *std::ranges::find(apple_systems, number, &AppleSystem::number);
}

struct AppleArgs {
    u32 system = 0;  // 0: not said
    bool ios = false;  // one of the two
    u32 oldest = 0;
    String sdk;
    Vec<String> frameworks;      // -framework
    Vec<String> framework_dirs;  // -F
};
AppleArgs apple_args;

// X.Y.Z as 0xXXXXYYZZ, or ~0.
u32 mach_version(StringView value) {
    u32 v = 0;
    const auto parts = Ftl::split(value, '.');
    if (value.empty() || parts.size() > 3) return ~0u;
    for (usize k = 0; k < parts.size(); ++k) {
        u32 n = parts[k].empty() ? ~0u : 0;
        for (char c : parts[k]) n = c >= '0' && c <= '9' && n < 0x10000 ? n * 10 + u32(c - '0') : ~0u;
        if (n > (k ? 0xffu : 0xffffu)) return ~0u;
        v |= n << (16 - 8 * k);
    }
    return v;
}
void apple_oldest(const char* option, StringView version) {
    apple_args.oldest = mach_version(version);
    if (apple_args.oldest == ~0u) Ftl::fatal("%s: a version is X.Y.Z", option);
}

// -target arm64-apple-ios17.0-simulator
void apple_triple(const char* triple) {
    const auto parts = Ftl::split(triple, '-');
    if (parts.size() < 3 || parts[1] != "apple") Ftl::fatal("-target %s: it has to be like arm64-apple-ios17.0", triple);
    if (parts[0] != "arm64") Ftl::fatal("-target %s: this ftlc makes code for arm64 only", triple);
    const usize digits = min(parts[2].find_first_of("0123456789"), parts[2].size());
    const StringView system = parts[2].substr(0, digits), kind = parts.size() > 3 ? parts[3] : StringView();
    if (system == "ios" && (kind.empty() || kind == "simulator")) apple_args.system = kind.empty() ? 2 : 7;
    else if ((system == "macos" || system == "macosx") && kind.empty()) apple_args.system = 1;
    else Ftl::fatal("-target %s: the choices are macos, ios and ios with -simulator at the end", triple);
    if (digits < parts[2].size()) apple_oldest(triple, parts[2].substr(digits));
}

// Xcode gives these to clang, and they change nothing here: modules, its index, how messages look. It reads a file with the
// messages (--serialize-diagnostics): an empty one, as they are in the build's log.
bool xcode_option(StringView a, const std::function<const char*()>& next) {
    if (a == "--serialize-diagnostics" || a == "-serialize-diagnostics") {
        return Ftl::write_output_file(next(), {"DIAG"}, false), true;
    }
    if (a == "-index-store-path" || a == "-index-unit-output-path" || a == "-ivfsstatcache") return next(), true;
    return a == "-gmodules" || a == "-fpascal-strings" || a == "-fasm-blocks" || a == "-fno-cxx-modules"
        || std::ranges::any_of(std::initializer_list<const char*>{"-fmodules", "-fbuild-session-", "-fmacro-backtrace-limit="},
            [&](const char* begin) { return a.starts_with(begin); });
}

// True if argv[i], with what follows it, is an option of this file.
bool apple_option(Options& o, int argc, char** argv, int& i) {
    if (!Ftl::Ftlx::apple) return false;
    const StringView a = argv[i];
    const auto next = [&] {
        if (i + 1 >= argc) Ftl::fatal("'%s' needs a value", argv[i]);
        return argv[++i];
    };
    if (xcode_option(a, next)) return true;
    if (a == "-target") return apple_triple(next()), true;
    if (a.starts_with("--target=")) return apple_triple(argv[i] + 9), true;
    if (a == "-isysroot") return apple_args.sdk = next(), true;
    if (a == "-framework") return apple_args.frameworks.push_back(next()), true;
    if (a == "-iframework") return o.system_dirs.push_back(next()), apple_args.framework_dirs.push_back(argv[i]), true;
    if (a.starts_with("-F")) {
        const String dir = a.size() > 2 ? String(a.substr(2)) : String(next());
        return o.include_dirs.push_back(dir), apple_args.framework_dirs.push_back(dir), true;
    }
    for (const char* of : {"-mmacosx-version-min=", "-mmacos-version-min=", "-miphoneos-version-min=", "-mios-version-min=",
             "-mios-simulator-version-min=", "-miphonesimulator-version-min="}) {
        if (!a.starts_with(of)) continue;
        apple_args.ios = of[2] == 'i';
        if (!apple_args.ios) apple_args.system = 1;
        else if (StringView(of).contains("simulator")) apple_args.system = 7;
        return apple_oldest(argv[i], a.substr(std::strlen(of))), true;
    }
    return false;
}

// What an SDK is for, by its own description ("iphonesimulator27.3"). False: it says nothing.
bool sdk_is_for(const String& dir, u32& system, u32& version) {
    String f;
    if (!Ftl::read_regular_file(dir + "/SDKSettings.json", f)) return false;
    constexpr StringView key = "\"CanonicalName\":\"";
    const usize at = f.find(key);
    if (at == String::npos) return false;
    StringView name = StringView(f).substr(at + key.size());
    name = name.substr(0, name.find('"'));
    for (const AppleSystem& s : apple_systems)
        if (name.starts_with(s.sdk)) {
            system = s.number, version = mach_version(name.substr(std::strlen(s.sdk)));
            return version != ~0u;
        }
    return false;
}

// Apple's SDK: the system's headers and libraries, as clang uses them.
const String& sdk(bool needed = true) {
    static const String found = [] {
        const AppleSystem& s = apple_system_of(Ftl::Ftlx::dyn.platform);
        const String inside = "/Platforms/" + String(s.folder) + ".platform/Developer/SDKs/" + s.folder + ".sdk";
        for (const String& dir : {apple_args.sdk, s.number == 1 ? String("/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk") : String(),
                 "/var/db/xcode_select_link" + inside, "/Applications/Xcode.app/Contents/Developer" + inside})
            if (!dir.empty() && file_exists(dir + "/usr/lib/libSystem.tbd")) return dir;
        return String();
    }();
    if (needed && found.empty()) {
        if (Ftl::Ftlx::dyn.platform != 1) Ftl::fatal("Apple's SDK for iOS is needed, and isn't installed: it comes with Xcode");
        Ftl::fatal("Apple's SDK is needed to link with other files, and isn't installed: xcode-select --install");
    }
    return found;
}

// All options are read: settles the system.
void settle_apple(Options& o) {
    Ftl::Ftlx::Dynamic& d = Ftl::Ftlx::dyn;
    AppleArgs& a = apple_args;
    u32 system = 0, version = 0;
    const auto fits = [&] { return a.system ? system == a.system : !a.ios || system != 1; };
    if (!a.sdk.empty()) {
        if (!file_exists(a.sdk + "/usr/lib/libSystem.tbd")) Ftl::fatal("-isysroot %s: there is no SDK of Apple's", a.sdk.c_str());
        if (sdk_is_for(a.sdk, system, version) && !fits()) Ftl::fatal("-isysroot %s: this SDK is for another system", a.sdk.c_str());
    } else if (const char* named = std::getenv("SDKROOT"); named && *named) {
        if (!sdk_is_for(named, system, version) || fits()) a.sdk = named;  // (as clang: one for another system doesn't count)
        else system = 0;
    }
    d.platform = a.system ? a.system : system ? system : a.ios ? 2 : 1;
    if (d.platform == 1) {
        if (a.oldest) d.oldest = max(a.oldest, d.oldest);  // (11.0 is the first for these processors)
    } else {
        d.system = true;
        if (o.compile_only) link_args.object_code = true;  // (Apple's linker reads the files)
        if (!version && !sdk_is_for(sdk(), system, version)) Ftl::fatal("%s: this SDK doesn't say its version", sdk().c_str());
        d.sdk = version, d.oldest = a.oldest ? a.oldest : version;
    }
    if (d.platform == 1 && !a.oldest) return;
    const String number = std::to_string((d.oldest >> 16) * 10000 + (d.oldest >> 8 & 0xff) * 100 + (d.oldest & 0xff));
    o.predefs += "#undef __ENVIRONMENT_MAC_OS_X_VERSION_MIN_REQUIRED__\n#undef __ENVIRONMENT_OS_VERSION_MIN_REQUIRED__\n"
                 "#define __ENVIRONMENT_OS_VERSION_MIN_REQUIRED__ " + number + "\n#define __ENVIRONMENT_"
        + (d.platform == 1 ? "MAC" : "IPHONE") + (d.platform == 1 ? "_OS_X" : "_OS") + "_VERSION_MIN_REQUIRED__ " + number + "\n"
        + (d.platform == 7 ? "#define __APPLE_EMBEDDED_SIMULATOR__ 1\n" : "");
}

// A header map: a file in a directory's place, in which Xcode tells where the headers of a project are. A hash table: words
// "hmap", version, where the texts begin, entries, buckets, longest value; then each bucket: name, directory, file name.
String mapped_header(const String& map, StringView name) {
    static std::map<String, String> read;
    const auto [it, isnew] = read.try_emplace(map);
    String& f = it->second;
    if (isnew && (!Ftl::read_regular_file(map, f) || f.size() < 24 || !f.starts_with("pamh"))) f.clear();
    const auto word = [&](usize at) {
        u32 v = 0;
        if (at + 4 <= f.size()) std::memcpy(&v, f.data() + at, 4);
        return v;
    };
    const auto text = [&](u32 at) { return word(8) + usize(at) < f.size() ? StringView(f.c_str() + word(8) + at) : StringView(); };
    const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; };
    for (u32 b = 0, n = f.empty() ? 0 : word(16); b < n && 24 + usize(b) * 12 < f.size(); ++b)
        if (const u32 key = word(24 + b * 12); key && std::ranges::equal(text(key), name, {}, lower, lower))
            return String(text(word(28 + b * 12))) + String(text(word(32 + b * 12)));
    return "";
}

// A header that isn't in 'dir' by its own name: <X/y.h> is X.framework/Headers/y.h in a directory with frameworks.
String framework_header(const String& dir, StringView name) {
    if (dir.ends_with(".hmap")) return mapped_header(dir, name);
    const usize slash = name.find('/');
    if (slash == StringView::npos || !(dir.ends_with("/Frameworks") || std::ranges::contains(apple_args.framework_dirs, dir))) return "";
    return dir + "/" + String(name.substr(0, slash)) + ".framework/Headers" + String(name.substr(slash));
}
