// ftlc-ext: what earlier layers ask C++ across files (ftlx/cxx), if it isn't built: members of Parser.
    static String ftlx_cxx_name(const Func*) { return {}; }
    static bool ftlx_everywhere(const Func*) { return false; }
    static bool ftlx_for_others(const Func*) { return false; }
    static bool ftlx_cxx_variables() { return false; }
    static void ftlx_touch_import(const String&) {}
    static void ftlx_touch_export(const String&) {}
    static Func* ftlx_std_init() { return nullptr; }
    static bool ftlx_may_raise(const Func*) { return true; }
