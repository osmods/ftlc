// ftlc-ext: what earlier layers ask -fabi=gnu (ftlx/gnu), if it isn't built: members of Parser.
    static String ftlx_gnu_symbol(const void*) { return {}; }
    static String ftlx_gnu_twin(const Func*) { return {}; }
    static void ftlx_other_form(const Func*) {}
    static bool ftlx_split(const Func*) { return false; }
    static Func* ftlx_gnu_part(Func* f) { return f; }
    static void ftlx_gnu_import_split(const Func*) {}
    static bool ftlx_gnu_classes() { return false; }
    static bool ftlx_gnu_shares() { return false; }
    static String ftlx_gnu_local(const Func*, u32, const Var*) { return {}; }
    static bool ftlx_gnu_member_slot(i64, i64&) { return false; }
    static bool ftlx_gnu_moves(const Func*, const Func*) { return false; }
