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
#ifdef FTLC_EXT_CXX
    static Expr* ftlx_gnu_store(Type*, Expr* obj) { return obj; }
    static Var* ftlx_gnu_type_info(Type*) { return nullptr; }
    static Vec<FtlxWord> ftlx_gnu_words_virtual(const FtlxTable&) { return {}; }
    static bool ftlx_gnu_fill_next() { return false; }
    static Expr* ftlx_gnu_cast(Type*, Type*, Var*) { return nullptr; }
    static i64 ftlx_gnu_slot(const Func*) { return 0; }
    static void ftlx_gnu_image(Var*) {}
#endif
