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
            else if (s.section && s.name == "_ftlx_main")
                Ftl::fatal(
                    "'%s' defines 'main': FTLC links other compilers' object files only into a program whose main it compiles",
                    d.objects_of_others[k].path.c_str());
            else if (s.section) lib.defines[String(s.name)];
            else needs.insert(s.name);
    }
    lib.needs.assign(needs.begin(), needs.end());
    d.libs.push_back(std::move(lib));
    return true;
}
// Is this file one of them? (Its first bytes tell.)
bool is_foreign(const String& path) {
    Vec<Ftl::Ftlx::ForeignObject> v;
    return is_object_path(path) && file_exists(path) && Ftl::Ftlx::read_foreign(path, v);
}
