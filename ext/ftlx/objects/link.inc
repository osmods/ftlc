// ftlc-ext: links real .o files. Included in driver/main.cpp before the function that runs a command.
// The program compiled here is only a main that starts each file and calls the user's; ftlx/objects/object.inc adds the files to it.

struct FtlxInput {
    Ftl::Ftlx::Object object;
    Ftl::Ftlx::ObjectHead head;
    bool member = false, used = false;
};

bool ftlx_is_real(StringView bytes) { return bytes.starts_with(Ftl::Ftlx::object_magic); }

// The members of an archive, or the file itself.
void ftlx_read_input(const String& path, Vec<FtlxInput>& to, bool& foreign) {
    String data = read_file(path.c_str());
    auto one = [&](String&& o, const String& what, bool member) {
        if (!ftlx_is_real(o)) return void(foreign = true);
        FtlxInput& in = to.emplace_back();
        in.object = {what, std::move(o)}, in.member = member;
    };
    if (!data.starts_with("!<arch>\n")) return one(std::move(data), path, false);
    Ftl::Ftlx::members(data, [&](StringView name, StringView body) { one(String(body), path + "(" + String(name) + ")", true); });
}


bool ftlx_has_objects(const Options& o) {
    for (const char* in : o.inputs) {
        if (!is_object_path(in)) continue;
        // (Its first bytes tell, but for an archive.)
        char first[16];
        const int fd = open(in, O_RDONLY | O_CLOEXEC);
        const isize n = fd < 0 ? -1 : read(fd, first, sizeof first);
        if (fd >= 0) close(fd);
        static_assert(sizeof first >= Ftl::Ftlx::object_magic.size());
        if (n >= 8 && !StringView(first, usize(n)).starts_with("!<arch>\n")) {
            if (ftlx_is_real(StringView(first, usize(n)))) return true;
            continue;
        }
        Vec<FtlxInput> v;
        bool foreign = false;
        ftlx_read_input(in, v, foreign);
        if (!v.empty()) return true;
    }
    return false;
}

int ftlx_link_objects(Options& opt, auto&& forked) {
    Ftl::Ftlx::Dynamic& d = Ftl::Ftlx::dyn;
    if (d.none) Ftl::fatal("object files with machine code: not with -nostdlib for now");
    Vec<FtlxInput> all;
    struct Read {
        Vec<FtlxInput> inputs;
        bool foreign = false;
    };
    Vec<Read> reads(opt.inputs.size());
    for (usize k = 0; k < opt.inputs.size(); ++k) {
        const char* in = opt.inputs[k];
        bool foreign = false;
        if (is_object_path(in)) {
            if (reads[k].inputs.empty() && !reads[k].foreign) ftlx_read_input(in, all, foreign);
            foreign |= reads[k].foreign;
            std::ranges::move(reads[k].inputs, std::back_inserter(all));
            if (foreign) Ftl::fatal("'%s' has no machine code: compile it with -c -fobject-code, as the other files", in);
            continue;
        }
        String to = Ftl::temp_root() + "/ftlc-unit-XXXXXX";
        int fd = mkstemp(to.data());
        if (fd < 0) Ftl::fatal("cannot create a temporary file: %s", std::strerror(errno));
        close(fd);
        int status = forked("compiling a source for the link", [&] {
            ftlx_unit_mode(opt);
            d.export_all = false;
            Vec<Unit> units;
            units.push_back(unit_from_source(opt, in, nullptr, k));
            opt.input = in, opt.deps = false;
            return compile(opt, &units, to.c_str());
        });
        if (!status) ftlx_read_input(to, all, foreign), all.back().object.path = in;
        unlink(to.c_str());
        if (status) return status;
    }
    for (usize k = 0; k < opt.libs.size();) {
        const String& name = opt.libs[k].second;
        String found;
        for (const String& dir : opt.lib_dirs)
            if (String p = dir + "/" + (name.starts_with(':') ? name.substr(1) : "lib" + name + ".a"); found.empty() && file_exists(p)) found = p;
        bool foreign = false;
        if (!found.empty()) ftlx_read_input(found, all, foreign);
        else if (!runtime_library(name)) Ftl::fatal("-l%s: not found", name.c_str());
        if (foreign) Ftl::fatal("'%s' has members without machine code: compile them with -c -fobject-code", found.c_str());
        opt.libs.erase(opt.libs.begin() + isize(k));
    }
    // A member of an archive is taken if something needs a name it defines.
    UnorderedMap<StringView, usize> in_member;
    for (usize k = 0; k < all.size(); ++k) {
        Ftl::Ftlx::ObjectIn in(all[k].object);
        all[k].head.read(in);
        const bool gnu = all[k].head.version == String(ftlc_public_version) + "-gnu";
        if (all[k].head.cxx && (gnu || all[k].head.version == ftlc_public_version) && gnu != Ftl::Ftlx::gnu)
            Ftl::fatal("'%s' was compiled with -fabi=%s, and this link is with -fabi=%s: use the same for all files", all[k].object.path.c_str(),
                gnu ? "gnu" : "ftlc", gnu ? "ftlc" : "gnu");
        if ((gnu || all[k].head.version == ftlc_public_version) && all[k].head.system != d.system)
            Ftl::fatal("'%s' was compiled for %s C library, and this link is for %s: use --libc=system for all files or for none",
                all[k].object.path.c_str(), d.system ? "ftlc's own" : "the system's", d.system ? "the system's" : "ftlc's own");
        if (!gnu && all[k].head.version != ftlc_public_version)
            Ftl::fatal("'%s' was made by ftlc %s: compile it again", all[k].object.path.c_str(), all[k].head.version.c_str());
    }
    UnorderedSet<StringView> defined;
    Vec<StringView> wanted;
    if (!d.shared) wanted.push_back("_ftlx_main");
    auto take = [&](FtlxInput& in) {
        in.used = true;
        for (const auto& n : in.head.defines) defined.insert(n.name);
        for (const String& n : in.head.needs) wanted.push_back(n);
    };
    for (usize k = 0; k < all.size(); ++k)
        if (!all[k].member) take(all[k]);
        else
            for (const auto& n : all[k].head.defines)
                if (Ftl::Ftlx::object_own_name(n.name, k) == n.name) in_member.try_emplace(n.name, k);
    for (usize k = 0; k < wanted.size(); ++k)
        if (auto it = in_member.find(wanted[k]); !defined.contains(wanted[k]) && it != in_member.end() && !all[it->second].used) take(all[it->second]);
    if (!d.shared && !defined.contains("_ftlx_main")) Ftl::fatal("undefined reference to 'main'");
    erase_if(wanted, [&](StringView n) { return defined.contains(n); });
    for (const char* n : Ftl::Ftlx::memory_names)
        if (defined.contains(n)) Ftl::fatal("object files with machine code cannot replace '%s' yet", n);

    // (one warning for each name)
    UnorderedSet<StringView> told;
    for (const FtlxInput& in : all)
        for (const String& n : in.head.inside)
            if (in.used && (defined.contains(n) || Ftl::Parser::ftlx_replaced(n)) && told.insert(n).second && !Ftl::diag_no_warnings())
                Ftl::diag_driver_message(false, "'" + n + "' in " + in.object.path + " stays the C library's, which is compiled into it, although "
                    + (defined.contains(n) ? "another file" : "a library") + " defines one: use --libc=system, or compile the sources in one command");

    // The program: one main, and the files as a library that defines and needs names.
    Ftl::Ftlx::Library lib;
    lib.path = lib.soname = "object files", lib.as_needed = lib.object = true;
    lib.needs.assign(wanted.begin(), wanted.end());
    wanted.clear(), defined.clear();
    String decls, std_init, init, tls_init, tls_fini;
    bool cxx = false;
    int level = 0;
    for (FtlxInput& in : all) {
        if (!in.used) continue;
        const usize n = d.objects.size();
        auto call = [&](const char* name, String& to) {
            String own = Ftl::Ftlx::object_own_name(name, n);
            lib.defines[own];
            decls += "void " + own + "(void);\n", to += own + "();\n";
        };
        for (const auto& [name, flags] : in.head.defines) {
            if (name == "__ftl_x_std_init") call("__ftl_x_std_init", std_init);
            else if (name == "__ftl_x_tls_init") call("__ftl_x_tls_init", tls_init);
            else if (name == "__ftl_x_tls_fini") call("__ftl_x_tls_fini", tls_fini);
            else lib.defines[name];
        }
        call("_ftlx_init", init);
        cxx |= in.head.cxx, level = max(level, in.head.opt_level);
        d.objects.push_back(std::move(in.object));
    }
    all.clear();
    String src = cxx ? "extern \"C\" {\n" : "";
    // (With the system's C library each file has a runtime of its own, as a library has: its start code does it all.)
    src += "int _ftlx_main(int, char**, char**);\n" + String(d.system ? "" : "void __ftl_x_units(void (*)(void), void (*)(void));\n") + decls;
    src += "static void tls_init(void) {\n" + tls_init + "}\nstatic void tls_fini(void) {\n" + tls_fini + "}\n";
    String start = (d.system ? "" : "__ftl_x_units(tls_init, tls_fini);\n") + std_init + init;
    if (d.shared)  // (the loader calls the first three by name, in every module: ftlx_link gives them the names)
        src += "void _ftlx_link_std_init(void) {\n" + std_init +
               "}\nvoid _ftlx_link_tls_init(void) { tls_init(); }\nvoid _ftlx_link_tls_fini(void) { tls_fini(); }\n"
               "__attribute__((constructor)) static void start(void) {\n" +
               init + "}\n";
    else src += "int main(int c, char** v, char** e) {\n" + start + "return _ftlx_main(c, v, e);\n}\n";
    if (cxx) src += "}\n";
    d.libs.push_back(std::move(lib));
    d.export_all = ftlx_args.export_all;
    opt.link.pie = opt.link.real_fnptr = Ftl::Ftlx::tables = true;
    if (opt.level_default) opt.opt_level = level;
    opt.inputs = {"/dev/null"}, opt.input = "/dev/null";
    Vec<Unit> units;
    units.push_back(unit_from_source(opt, opt.input));
    units[0].src = std::move(src), units[0].cxx = cxx, units[0].shown = "<link>", units[0].no_warnings = true, units[0].fresh = true;
    return compile(opt, &units, nullptr);
}
