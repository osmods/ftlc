// .o and .a files of other compilers on the command line.

constexpr const char* no_source = "/dev/null";
void foreign_place(usize sources) {
    for (Ftl::Ftlx::ForeignObject& o : Ftl::Ftlx::dyn.objects_of_others)
        if (!o.place) o.place = 2 * sources + 1;
}

// The object files of another compiler: a library with what they define, of which the link takes what is needed.
bool read_object(const String& path) {
    Ftl::Ftlx::Dynamic& d = Ftl::Ftlx::dyn;
    const usize from = d.objects_of_others.size();
    if (!Ftl::Ftlx::read_foreign(path, d.objects_of_others)) return false;
    Ftl::Ftlx::Library lib;
    lib.path = lib.soname = path, lib.as_needed = lib.object = true;
    UnorderedSet<StringView> needs;
    for (usize k = from; k < d.objects_of_others.size(); ++k) {
        const Ftl::Ftlx::Elf e(d.objects_of_others[k]);
        d.from_ftlc |= !e.info().empty();
        for (const Ftl::Ftlx::Elf::Symbol& s : e.symbols)
            if (s.bind == Ftl::Ftlx::Elf::Local || s.name.empty()) continue;
            else if (s.section) lib.defines[String(s.name)], d.main_in_object |= s.name == "_ftlx_main";
            else needs.insert(s.name);
    }
    lib.needs.assign(needs.begin(), needs.end());
    d.libs.push_back(std::move(lib));
    return true;
}
// A Mach-O object file, an archive that has one, or a file for several processors. (ftlc's own with the source aren't.)
bool mac_object(const String& path) {
    String f;
    if (!Ftl::read_regular_file(path, f)) return false;
    const StringView d = f;
    bool ours = false;
    auto machine = [&](StringView o) {
        if (o.size() < 64 || Ftl::get_le<u32>(o, 0) != 0xfeedfacf || Ftl::get_le<u32>(o, 12) != 1) return false;
        const bool source = o.substr(40, 5) == StringView("FTLC\0", 5);
        ours |= source;
        return !source;
    };
    if (d.starts_with("\xca\xfe\xba\xbe")) return true;
    if (!d.starts_with("!<arch>\n")) return machine(d);
    bool any = false;
    Ftl::Ftlx::members(d, [&](StringView, StringView body, StringView head) {
        if (head.starts_with("#1/")) body.remove_prefix(min<usize>(std::strtoull(String(head.substr(3, 13)).c_str(), nullptr, 10), body.size()));
        any |= machine(body);
    });
    if (any && ours) Ftl::fatal("'%s' has members with and without machine code: put them in two archives", path.c_str());
    return any;
}
// Is this file one of them? (Its first bytes tell.)
bool is_foreign(const String& path) {
    if (Ftl::Ftlx::apple) return is_object_path(path) && mac_object(path);
    Vec<Ftl::Ftlx::ForeignObject> v;
    return is_object_path(path) && file_exists(path) && Ftl::Ftlx::read_foreign(path, v);
}
