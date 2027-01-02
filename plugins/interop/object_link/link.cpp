// Links .o files that ftlc made (-c -fobject-code), or that have the program's main.
// The program compiled here is only a main that starts each file and calls the user's; object_link/foreign.cpp adds the
// files to it.

// (gcc's files with a program from source need nothing of this: that one's start code runs theirs.)
bool has_objects(const Options& o) {
    const Ftl::Ftlx::Dynamic& d = Ftl::Ftlx::dyn;
    return d.main_in_object || d.from_ftlc || (!o.inputs.empty() && o.inputs[0] == no_source);
}

// Whether what file FROM was compiled for is what this link is for.
void check_object(const String& path, const Ftl::Ftlx::ObjectHead& head) {
    const Ftl::Ftlx::Dynamic& d = Ftl::Ftlx::dyn;
    const bool gnu = head.version == String(ftlc_public_version) + "-gnu";
    if (!gnu && head.version != ftlc_public_version)
        Ftl::fatal("'%s' was made by ftlc %s: compile it again", path.c_str(), head.version.c_str());
    if (head.cxx && gnu != Ftl::Ftlx::itanium)
        Ftl::fatal("'%s' was compiled with -fabi=%s, and this link is with -fabi=%s: use the same for all files",
            path.c_str(), gnu ? "gnu" : "ftlc", gnu ? "ftlc" : "gnu");
    if (head.system != d.system)
        Ftl::fatal(
            "'%s' was compiled for %s C library, and this link is for %s: use --libc=system for all files or for none",
            path.c_str(), d.system ? "ftlc's own" : "the system's", d.system ? "the system's" : "ftlc's own");
}

int link_objects(Options& opt, const std::function<int(const char*, const std::function<int()>&)>& forked) {
    using Ftl::Ftlx::Elf;
    Ftl::Ftlx::Dynamic& d = Ftl::Ftlx::dyn;
    if (d.none) Ftl::fatal("object files with machine code: not with -nostdlib for now");
    Vec<Ftl::Ftlx::ForeignObject>& all = d.objects_of_others;
    for (usize k = 0; k < opt.inputs.size(); ++k) {
        const char* in = opt.inputs[k];
        if (in == no_source) continue;
        if (is_object_path(in))
            Ftl::fatal("'%s' has no machine code: compile it with -c -fobject-code, as the other files", in);
        String to = Ftl::temp_root() + "/ftlc-unit-XXXXXX";
        int fd = mkstemp(to.data());
        if (fd < 0) Ftl::fatal("cannot create a temporary file: %s", std::strerror(errno));
        close(fd);
        int status = forked("compiling a source for the link", [&] {
            d.objects_of_others.clear(), d.objects_of_others_last.clear();
            unit_mode(opt);
            d.export_all = false;
            Vec<Unit> units;
            units.push_back(unit_from_source(opt, in, nullptr, k));
            opt.input = in, opt.deps = false;
            return compile(opt, &units, to.c_str());
        });
        if (!status && Ftl::Ftlx::read_foreign(to, all)) all.back().path = in, all.back().place = 2 * k + 2;
        unlink(to.c_str());
        if (status) return status;
    }
    std::ranges::stable_sort(all, {}, [](const auto& o) { return o.place ? o.place : ~usize{0}; });  // (-l: last)

    // A member of an archive is taken if something needs a name it defines.
    Vec<std::unique_ptr<Elf>> files;
    for (const auto& o : all) files.push_back(std::make_unique<Elf>(o));
    Vec<bool> used(all.size());
    UnorderedMap<StringView, usize> in_member;
    UnorderedSet<StringView> defined;
    Vec<StringView> wanted;
    if (!d.shared) wanted.push_back("_ftlx_main");
    auto each_name = [&](usize k, auto&& fn) {
        for (const Elf::Symbol& s : files[k]->symbols)
            if (s.bind != Elf::Local && !s.name.empty()) fn(s, s.section != Elf::Undefined);
    };
    auto take = [&](usize k) {
        used[k] = true;
        each_name(k, [&](const Elf::Symbol& s, bool here) {
            if (here) defined.insert(s.name);
            else if (s.bind == Elf::Global) wanted.push_back(s.name);
        });
    };
    for (usize k = 0; k < all.size(); ++k)
        if (!all[k].member) take(k);
        else each_name(k, [&](const Elf::Symbol& s, bool here) { if (here) in_member.try_emplace(s.name, k); });
    for (usize k = 0; k < wanted.size(); ++k)
        if (auto it = in_member.find(wanted[k]);
            !defined.contains(wanted[k]) && it != in_member.end() && !used[it->second])
            take(it->second);
    if (!d.shared && !defined.contains("_ftlx_main")) Ftl::fatal("undefined reference to 'main'");
    for (const char* n : Ftl::Ftlx::memory_names)
        if (defined.contains(n)) Ftl::fatal("object files with machine code cannot replace '%s' yet", n);

    // The program: one main, and the files as a library that defines and needs names.
    Ftl::Ftlx::Library lib;
    lib.path = lib.soname = "object files", lib.as_needed = lib.object = true;
    UnorderedSet<StringView> needs, told;
    for (StringView n : wanted)
        if (!defined.contains(n)) needs.insert(n);
    lib.needs.assign(needs.begin(), needs.end());
    String decls, std_init, init, tls_init, tls_fini;
    bool cxx = Ftl::Ftlx::apple && Ftl::Ftlx::other_std;
    int level = 0, number = 0;
    for (usize k = 0; k < all.size(); ++k) {
        if (!used[k]) continue;
        each_name(k, [&](const Elf::Symbol& s, bool here) { if (here) lib.defines[String(s.name)]; });
        const StringView info = files[k]->info();
        if (info.empty()) continue;  // (another compiler's)
        Ftl::Ftlx::Object text{all[k].path, String(info)};
        Ftl::Ftlx::ObjectIn in(text);
        Ftl::Ftlx::ObjectHead head;
        head.read(in);
        check_object(all[k].path, head);
        cxx |= head.cxx, level = max(level, head.opt_level), d.objects_isa |= head.isa;
        for (const String& n : head.inside)  // (one warning for each name)
            if ((defined.contains(n) || Ftl::PluginParser::is_replaced(n)) && told.insert(*new String(n)).second
                && !Ftl::diag_no_warnings())
                Ftl::diag_driver_message(false,
                    "'" + n + "' in " + all[k].path + " stays the C library's, which is compiled into it, although "
                        + (defined.contains(n) ? "another file" : "a library")
                        + " defines one: use --libc=system, or compile the sources in one command");
        all[k].number = number++;
        for (const Elf::Symbol& s : files[k]->symbols) {
            if (s.bind != Elf::Local || s.type != Elf::Func) continue;
            const String own = Ftl::Ftlx::object_own_name(s.name, usize(all[k].number));
            if (own == s.name) continue;
            String& to = s.name == "_ftlx_init" ? init
                : s.name == "__ftl_x_std_init"  ? std_init
                : s.name == "__ftl_x_tls_init"  ? tls_init
                                                : tls_fini;
            lib.defines[own];
            decls += "void " + own + "(void);\n", to += own + "();\n";
        }
    }
    files.clear();
    Vec<Ftl::Ftlx::ForeignObject> stay;
    for (usize k = 0; k < all.size(); ++k)
        if (used[k]) stay.push_back(std::move(all[k])), stay.back().member = false;
    all = std::move(stay);
    erase_if(d.libs, [](const auto& l) { return l.object; });
    d.libs.push_back(std::move(lib));

    String src = cxx ? "extern \"C\" {\n" : "";
    // (With the system's C library each file has a runtime of its own, as a library has: its start code does it all.)
    src += "int _ftlx_main(int, char**, char**);\n"
        + String(d.system ? "" : "void __ftl_x_units(void (*)(void), void (*)(void));\n") + decls;
    src += "static void tls_init(void) {\n" + tls_init + "}\nstatic void tls_fini(void) {\n" + tls_fini + "}\n";
    String start = (d.system ? "" : "__ftl_x_units(tls_init, tls_fini);\n") + std_init + init;
    if (d.shared)  // (the loader calls the first three by name, in every module: ForeignLink::start_functions gives
                   // them the names)
        src += "void _ftlx_link_std_init(void) {\n" + std_init +
               "}\nvoid _ftlx_link_tls_init(void) { tls_init(); }\nvoid _ftlx_link_tls_fini(void) { tls_fini(); }\n"
               "__attribute__((constructor)) static void start(void) {\n" +
               init + "}\n";
    else src += "int main(int c, char** v, char** e) {\n" + start + "return _ftlx_main(c, v, e);\n}\n";
    if (cxx) src += "}\n";
    d.export_all = link_args.export_all;
    opt.link.pie = opt.link.fn_addresses = Ftl::Ftlx::class_tables = true;
    set_switches(d);
    if (opt.level_default) opt.opt_level = level;
    opt.inputs = {no_source}, opt.input = no_source;
    Vec<Unit> units;
    units.push_back(unit_from_source(opt, opt.input));
    units[0].src = std::move(src), units[0].cxx = cxx, units[0].shown = "<link>", units[0].no_warnings = true,
    units[0].fresh = true;
    return compile(opt, &units, nullptr);
}
