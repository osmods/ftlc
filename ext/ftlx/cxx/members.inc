// ftlc-ext, C++ across files: members of Parser (included inside the class by ftlx/parser_members.inc).
    // C++ across files: ftlx/cxx/cxx.cpp.
    // The last three: -fabi=gnu, a class with virtual bases.
    struct FtlxTable { Type* c; u32 word; Var* g; i32 node = -1; Type* whole = nullptr; u32 base = 0; };
    // Vcall: also what the class table has that many bytes before the first slot.
    struct FtlxOne { Type* c; Func* impl; u32 at, to; i64 delta; i64 vcall = 0; };
    struct FtlxThrown { Type* t; Var* g; };
    struct FtlxCallable { Var* g; Func *manage, *call; i64 number; };
    Vec<FtlxTable> ftlx_tables_;
    Vec<FtlxThrown> ftlx_thrown_;
    Vec<FtlxCallable> ftlx_new_callables_;
    UnorderedMap<String, Var*> ftlx_callables_;
    usize ftlx_filled_ = 0, ftlx_thrown_filled_ = 0, ftlx_callables_filled_ = 0, ftlx_scanned_ = 0, ftlx_seen_globals_ = 0;
    const FtlxOne* ftlx_one_ = nullptr;
    bool ftlx_marking_ = false;
    Var* ftlx_caught_ = nullptr;
    Func* ftlx_release_ = nullptr;
    UnorderedMap<StructDef*, bool> ftlx_words_;
    UnorderedMap<u32, Var*> ftlx_by_name_;
    UnorderedSet<const Var*> ftlx_settled_vars_, ftlx_inline_vars_, ftlx_std_vars_, ftlx_once_;
    UnorderedSet<const Var*> ftlx_late_members_;  // static members with their value outside the class, constants declared extern: other files may not know it
    String ftlx_cxx_name(Func* f, bool library = false);
    Var* ftlx_type(Type* t);
    UnorderedMap<String, Var*> ftlx_type_vars_;
    UnorderedMap<Var*, Type*> ftlx_typeids_;
    // Templates: ftlx/cxx/templates.cpp.
    UnorderedMap<const Func*, bool> ftlx_specials_;  // explicit specializations: inline?
    bool ftlx_everywhere(const Func* f) const;
    // members and friends that are inline only by their declaration in the class: upstream forgets it, and its optimizer decides by that
    UnorderedSet<const Func*> ftlx_inline_;
    void ftlx_note_inline(const Func* f, bool is_inline) { if (is_inline && f && Ftlx::tables && !in_runtime()) ftlx_inline_.insert(f); }
    void ftlx_note_special(Func* f, bool is_inline);
    void ftlx_note_special(Func* f, usize from);
    bool ftlx_note_special(Type* cls, Var* v, usize from);
    void ftlx_define_special(TemplateDef* m, const Vec<TArg>& args);
    UnorderedSet<const Func*> ftlx_instances_;  // explicitly instantiated here: for the other files
    bool ftlx_instantiating_ = false;
    Func* ftlx_instantiated(Func* f);
    bool ftlx_instantiates_ = false;  // functions inside such a class were made
    bool ftlx_instantiates(Func* m);
    bool ftlx_for_others(const Func* f) const;
    bool ftlx_instantiate_member(usize at);
    void ftlx_instantiate(Type* cls, u32 name, Type* fty);
    bool ftlx_instantiate(TemplateDef* m, const Vec<TArg>& args);
    void ftlx_instantiate(u32 name);
    // Names: ftlx/cxx/names.cpp.
    struct EnumDef;
    struct FtlxEnum { StructDef* owner; Func* fn; u32 name, nth; };
    UnorderedMap<const Type*, FtlxEnum> ftlx_enums_;
    UnorderedMap<const Func*, Vec<TArg>> ftlx_inst_args_;
    UnorderedMap<const Var*, Pair<StructDef*, u32>> ftlx_members_;
    UnorderedMap<const Var*, Pair<TemplateDef*, Vec<TArg>>> ftlx_var_insts_;
    void ftlx_note_enum(const Type* t, StructDef* owner, u32 name);
    void ftlx_note_typedef(const Type* t, u32 name);
    void ftlx_note_inst(const Func* f, const Vec<TArg>& args);
    void ftlx_note_member(const Var* v, StructDef* sd, u32 name);
    void ftlx_note_var_inst(const Var* v, TemplateDef* td, const Vec<TArg>& args);
    Pair<TemplateDef*, Vec<TArg>> ftlx_constant_of_{};  // the instance vtmpl_const_expr_ is the value of
    bool ftlx_put_ns(u32 ns, String& r);
    bool ftlx_of_each_ = false;  // a key just made is of something each read of a header has its own of
    UnorderedMap<const Func*, Type*> ftlx_thunk_of_;  // the function a closure is as a pointer
    bool ftlx_put_local(Func* f, u32 name, u32 nth, String& r);
    bool ftlx_put_class(StructDef* sd, String& r);
    bool ftlx_put_enum(const Type* t, const EnumDef& d, String& r);
    bool ftlx_put_template(TemplateDef* td, String& r);
    bool ftlx_put_arg(const TArg& a, String& r);
    template <class Args> bool ftlx_put_args(const Args& args, String& r);
    bool ftlx_put_type(Type* t, String& r);
    bool ftlx_put_func(Func* f, String& r);
    bool ftlx_put_var(Var* v, String& r);
    String ftlx_key_of(const Func* f);  // ftlx/whole_cxx.cpp
    String ftlx_key_of(const Var* v);
    bool ftlx_exports(const String& name) const;
    bool ftlx_share(Var* v, const String& name);
    bool ftlx_cxx_variables();
    Func* ftlx_touch_ = nullptr;
    Vec<Stmt*> ftlx_touches_;
    void ftlx_touch_import(const String& name);
    void ftlx_touch_export(const String& name);
    void ftlx_once_list(Vec<Stmt*>& from, bool tls);
    Func* ftlx_std_init();
    void ftlx_init_once();
    Var* ftlx_std_only_ = nullptr;
    Func* ftlx_std_init_ = nullptr;
    Var* ftlx_table(Type* c, u32 word);
    Pair<Var*, i64> ftlx_word_table(Type* c, u32 word);
    Expr* ftlx_store_words(Type* c, Expr* obj);
    Expr* ftlx_entry_of(Expr* table, i64 k);
    struct FtlxWord {  // a number, or a function's address
        i64 v = 0;
        Func* f = nullptr;
        Var* g = nullptr;
        FtlxWord(Var* x) : g(x) {}
        FtlxWord(i64 n) : v(n) {}
        FtlxWord(int n) : v(n) {}
        FtlxWord(Func* g) : f(g) {}
    };
    Expr* ftlx_place(Type* from, Var* p, SrcLoc loc);
    Func* ftlx_slot(const FtlxTable& t, Func* f, FtlxOne* out = nullptr);
    void ftlx_data_words(Var* g, const Vec<FtlxWord>& w);
    void ftlx_put_typeid(Var* g, u32 at, Type* t);
    Func* ftlx_own_delete(Type* c, bool destroying);
    void ftlx_fill_table(FtlxTable t);
    Expr* ftlx_exc_alloc(Var* p, Type* t, SrcLoc loc);
    int ftlx_exc_number(int id);
    void ftlx_fill_thrown(FtlxThrown x);
    static bool ftlx_may_raise(const Func* f);
    void ftlx_exc_finish();
    Func* ftlx_aside_ = nullptr;
    void ftlx_exc_aside();
    void ftlx_exc_outside();
    void ftlx_exc_current();
    Expr* ftlx_callable(Type* cls, Type* fty, i64 number);
    void ftlx_callable_entry(Func* d, Stmt* body, usize entry);
    void ftlx_call_address(Func* h, Type* fty, usize n, Expr* target);
    void ftlx_finish_polymorphism();
    bool ftlx_image(Var* g, bool write);
    bool ftlx_has_words(Type* t);
    void ftlx_finish();
    String ftlx_own_name(Func* f, bool library = false);
    bool ftlx_put_dep(Type* t, String& r);
    Expr* ftlx_call_with(Func* to, const Vec<Expr*>& args);
    Func* ftlx_adjuster(const String& name, Func* f, const FtlxOne& one);
