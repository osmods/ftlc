// -c -fobject-code.

// A file by itself: names it doesn't define are other files', but for the system's C library.
void ftlx_unit_mode(Options& o) {
    Ftl::Ftlx::Dynamic& d = Ftl::Ftlx::dyn;
    d.libs.clear();
    ftlx_system_libraries(d);
    if (d.none) Ftl::fatal("-fobject-code: not with -nostdlib for now");
    d.unit = d.shared = o.link.pie = o.link.fn_addresses = Ftl::Ftlx::class_tables = Ftl::Plugin::objects.on = true;
    ftlx_switches(d);
}

// The options of this file: true if A was one.
bool ftlx_object_option([[maybe_unused]] Options& o, StringView a) {
    if (a == "-fobject-code" || a == "-fno-object-code") return ftlx_args.object_code = a[2] == 'o', true;
    return false;
}
