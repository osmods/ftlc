// ftlc-ext: .o and .a files of other compilers on the command line. Included by ftlx/driver.inc.

// The object files of another compiler: a library with what they define, of which the link takes what is needed.
bool ftlx_read_foreign(const String& path) {
    Ftl::Ftlx::Dynamic& d = Ftl::Ftlx::dyn;
    const usize from = d.objects_of_others.size();
    if (!Ftl::Ftlx::read_foreign(path, d.objects_of_others)) return false;
    Ftl::Ftlx::Library lib;
    lib.path = lib.soname = path, lib.as_needed = lib.object = true;
    UnorderedSet<StringView> needs;
    for (usize k = from; k < d.objects_of_others.size(); ++k)
        for (const Ftl::Ftlx::Elf::Symbol& s : Ftl::Ftlx::Elf(d.objects_of_others[k]).symbols)
            if (s.bind == Ftl::Ftlx::Elf::Local || s.name.empty()) continue;
            else if (s.section && s.name == "main")
                Ftl::fatal("'%s' defines 'main': FTLC links other compilers' object files only into a program whose main it compiles",
                    d.objects_of_others[k].path.c_str());
            else if (s.section) lib.defines[String(s.name)];
            else needs.insert(s.name);
    lib.needs.assign(needs.begin(), needs.end());
    d.libs.push_back(std::move(lib));
    return true;
}
// Is this file one of them? (Its first bytes tell.)
bool ftlx_is_foreign(const String& path) {
    Vec<Ftl::Ftlx::ForeignObject> v;
    return is_object_path(path) && file_exists(path) && Ftl::Ftlx::read_foreign(path, v);
}
