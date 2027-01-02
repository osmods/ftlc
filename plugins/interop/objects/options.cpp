// -c -fobject-code.

// A file by itself: names it doesn't define are other files', but for the system's C library.
void unit_mode(Options& o) {
    Ftl::Ftlx::Dynamic& d = Ftl::Ftlx::dyn;
    d.libs.clear();
    system_libraries(d);
    if (Ftl::Ftlx::windows && !d.none) Ftl::fatal("-fobject-code on Windows needs -nostdlib for now");
    d.unit = d.shared = o.link.pie = o.link.fn_addresses = Ftl::Ftlx::class_tables = Ftl::Plugin::objects.on = true;
    set_switches(d);
}

// The options of this file: true if A was one.
bool object_option([[maybe_unused]] Options& o, StringView a) {
    if (a == "-fobject-code" || a == "-fno-object-code") return link_args.object_code = a[2] == 'o', true;
    return false;
}
