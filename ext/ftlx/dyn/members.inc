// ftlc-ext, shared libraries: members of Parser (included inside the class by ftlx/parser_members.inc).
    // Dynamic linking: ftlx/dyn/dynamic.cpp.
    bool ftlx_c_named(const Func* f) const;
    bool ftlx_own_version(const Func* f) const;
    void ftlx_unit_name(const String& name, bool weak, bool hidden);
    void ftlx_import(Func* f, String symbol);
    void ftlx_import_address(Func* f, String symbol);
    bool ftlx_import_runtime();
    void ftlx_dynamic_start();
    bool ftlx_statics();
    bool ftlx_dynamic();
    Func* ftlx_pop_ = nullptr;
    UnorderedSet<const Func*> ftlx_stateful(UnorderedSet<const Func*>* direct = nullptr) const;
    bool ftlx_call_outside(const Func* f);
    Type* ftlx_outside_type(Func* f);
    UnorderedSet<const void*> ftlx_exported_;
    UnorderedSet<String> ftlx_wanted_, ftlx_offered_;
    bool ftlx_offers(StringView n);
    static bool ftlx_not_c_library(StringView n);
    bool ftlx_replace_runtime();
    Vec<Func*> ftlx_kept_;
    bool ftlx_dynamic_started_ = false;
public:
    static void ftlx_visibility(const LexResult& lx, usize from);
    static bool ftlx_replaced(StringView n);
private:
