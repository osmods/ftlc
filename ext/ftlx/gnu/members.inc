// ftlc-ext, -fabi=gnu: members of Parser (included inside the class by ftlx/parser_members.inc).
    UnorderedMap<String, Var*> ftlx_gnu_vars_;
    std::map<StructDef*, Var*> ftlx_gnu_types_;  // (its places stay when others are added)
    Func* ftlx_gnu_cast_ = nullptr;
    Var* ftlx_gnu_outside(const String& symbol);
    Var* ftlx_gnu_type(Type* c);
    Var* ftlx_gnu_type_info(Type* t);
    std::map<String, Var*> ftlx_gnu_infos_;
    Vec<Pair<Var*, String>> ftlx_gnu_infos_named_;  // their symbols
    usize ftlx_gnu_infos_done_ = 0;
    Expr* ftlx_gnu_typeid(Type* t, Type* as, SrcLoc loc);
    bool ftlx_gnu_name_done_ = false;
    Expr* ftlx_gnu_bad_typeid(SrcLoc loc);
    Func* ftlx_gnu_bad_typeid_ = nullptr;
    Expr* ftlx_gnu_cast(Type* from, Type* to, Var* p);
    void ftlx_gnu_member_call(Expr* b, Type* mt);
    Expr* ftlx_gnu_member_cast(Expr* e, Type* to, i64 delta);
    void ftlx_gnu_member_data(Var* g, u32 off, const Expr* e);
    bool ftlx_gnu_member_slot(i64 id, i64& word);
    bool ftlx_gnu_has_member(Type* t);
    Expr* ftlx_gnu_nulls(Expr* obj);
    void ftlx_gnu_image(Var* g);
    // C++ symbols as g++ has them (ftlx/gnu/itanium.cpp).
public:
    struct FtlxSymbol { String r; Vec<String> seen; Vec<u32> tags; };  // (tags: abi_tag names of the namespaces that r mentions)
    UnorderedMap<u32, u32> ftlx_ns_tags_;  // namespace, function -> abi_tag
    UnorderedMap<const Func*, u32> ftlx_fn_tags_;
    Type* ftlx_f128_ = nullptr;  // -fabi=gnu: __float128, a type of its own beside _Float128
    Type* ftlx_float128();
    Expr* ftlx_float128_result(Expr* e);
    Expr* ftlx_as(Expr* e, Type* t);
    UnorderedMap<const StructDef*, u32> ftlx_class_tags_;
    u32 ftlx_class_tag(StructDef* sd, TemplateDef* td);
public:
    static u32 ftlx_abi_tag(const LexResult& lx, usize at);
private:
    String ftlx_gnu_tags(Type* of, StructDef* outer, u32 ns, const Func* f);
private:
    bool ftlx_gnu_ns(u32 ns, FtlxSymbol& o);
    bool ftlx_gnu_scope(StructDef* outer, u32 ns, FtlxSymbol& o);
    bool ftlx_gnu_nested(StructDef* outer, u32 ns) const;
    static const char* ftlx_gnu_std_class(StructDef* sd);
    bool ftlx_gnu_class_name(StructDef* sd, FtlxSymbol& o);
    bool ftlx_gnu_class(StructDef* sd, FtlxSymbol& o);
    bool ftlx_gnu_enum(const Type* t, const EnumDef& d, FtlxSymbol& o);
    bool ftlx_gnu_arg(const TArg& a, FtlxSymbol& o);
    bool ftlx_gnu_symbol_type(Type* t, FtlxSymbol& o);
    bool ftlx_gnu_own_name(Func* f, char part, FtlxSymbol& o);
    String ftlx_gnu_symbol(Func* f, char part = '1');  // of a constructor or destructor: '1' of a whole object, '2' of a part, '0' and frees it
    String ftlx_gnu_symbol(Var* v);
    String ftlx_gnu_twin(Func* f);
    void ftlx_other_form(Func* f);
    i64 ftlx_gnu_slot(const Func* f);
    // Virtual bases (ftlx/gnu/gnu.cpp).
    struct FtlxNode { Type* t; i32 up; u32 off; bool virt, lost; i32 claimed; u32 paths; };
    struct FtlxNeg { Type* v; Func* f; Type* in = nullptr; u32 off = 0; };  // (f's class is in the virtual base 'in', at off)
    struct FtlxVttWord { Type* a; u32 base; i32 node; };
    struct FtlxVttPart { Type* t; u32 off; usize at; };
    struct FtlxVtt { Vec<FtlxVttWord> words; Vec<FtlxVttPart> parts; Vec<Pair<i32, usize>> second; };
    std::map<StructDef*, Pair<Type*, bool>> ftlx_primaries_;
    std::map<StructDef*, FtlxVtt> ftlx_vtt_forms_;
    std::map<StructDef*, Var*> ftlx_vtt_vars_;
    std::map<const Func*, Pair<Var*, Var*>> ftlx_vtts_;  // constructors, destructors: 'this', where the addresses of its tables are
    std::map<const Var*, Expr*> ftlx_parts_;  // the object a pointer was made from
    Var* ftlx_vtt_next_ = nullptr;
    Vec<FtlxNode> ftlx_nodes(Type* c, bool own);
    Pair<Type*, bool> ftlx_primary(Type* c);
    bool ftlx_nearly_empty(Type* c);
    void ftlx_negative(Type* c, bool virt, Vec<FtlxNeg>& out);
    void ftlx_vcalls(Type* c, Type* in, u32 off, Vec<FtlxNeg>& out);
    struct FtlxSlot { i32 root, first; bool unused; };
    FtlxSlot ftlx_slot_of(const Vec<FtlxNode>& ns, i32 i, usize slot, const std::function<i64(usize)>& at);
    u32 ftlx_gnu_vbases(Type* st, u32& align, u32 align_as, u32 empties);
    bool ftlx_gnu_moves(Func* m, Func* v);
    i64 ftlx_mapped(const Vec<FtlxNode>& ns, usize i, Type* whole, u32 base);
    i32 ftlx_node_at(const Vec<FtlxNode>& ns, Type* t, u32 off);
    usize ftlx_gnu_owner(const Vec<FtlxNode>& ns, usize i, Type* whole, u32 base);
    Pair<Var*, i64> ftlx_gnu_table(Type* c, i32 node, Type* whole, u32 base);
    Vec<FtlxWord> ftlx_gnu_words_virtual(const FtlxTable& t);
    // All tables of a class are one variable, as in g++'s _ZTV symbol: parts in order, first: where the slots of each begin, in bytes.
    struct FtlxGroup { Type* c; Var* g; Vec<FtlxTable> parts; Vec<i64> first; };
    std::deque<FtlxGroup> ftlx_groups_;
    std::map<StructDef*, usize> ftlx_group_of_;
    usize ftlx_groups_filled_ = 0;
    const FtlxGroup& ftlx_gnu_group(Type* c);
    void ftlx_gnu_fill_group(usize k);
    bool ftlx_gnu_fill_next() { return ftlx_groups_filled_ < ftlx_groups_.size() && (ftlx_gnu_fill_group(ftlx_groups_filled_++), true); }
    // What of a class other files call by name (ftlx/gnu/itanium.cpp).
    std::set<const Func*> ftlx_gnu_seen_;
    std::set<String> ftlx_gnu_thunks_;
    struct FtlxShared { const char* what; Type* c; Var* g; };
    Vec<FtlxShared> ftlx_gnu_shared_;  // by which every file has the same: tables, VTTs, type_info
    usize ftlx_gnu_shared_done_ = 0;
    bool ftlx_gnu_offer(const String& name, Func* f, bool weak);
    bool ftlx_gnu_shares();
    bool ftlx_gnu_classes();
    void ftlx_gnu_vthunks(Type* c);
    std::set<StructDef*> ftlx_gnu_vthunks_done_;
    struct FtlxThunk { Func* f; FtlxOne one; Func *slot, *deleter; i64 nv, vcall; };
    Vec<FtlxThunk> ftlx_gnu_pending_;
    usize ftlx_gnu_pending_done_ = 0;
    void ftlx_gnu_thunk(const FtlxThunk& x);
    void ftlx_gnu_thunk(const FtlxTable& t, Func* f, const FtlxOne& one, Func* slot, Func* deleter, i64 nv, i64 vcall);
    // Static variables of inline functions: g++'s guard beside ftlc's own.
    Vec<Pair<Var*, String>> ftlx_gnu_guards_;
    usize ftlx_gnu_guards_done_ = 0;
    Func* ftlx_gnu_guard_[2] = {};
    String ftlx_gnu_local(Func* f, u32 name, const Var* v);
    Expr* ftlx_gnu_static(u32 name, Var* v, Var* guard, Expr* init, Expr* done, SrcLoc loc);
    bool ftlx_split(const Func* f) const;
    // ftlx/gnu/signature.cpp
    struct FtlxPiece {
        String text;
        u32 ns = 0;
        Type* type = nullptr;
        Vec<TArg> args;
        bool with = false;  // <args>
    };
    struct FtlxSignature {
        Type* type = nullptr;
        Vec<i64> of_param;
        i64 head = 0, trailing = 0;
    };
    template <class Args> bool ftlx_gnu_args(const Args& args, FtlxSymbol& o, const FtlxSignature* s = nullptr);
    static constexpr i64 ftlx_expr_base = dependent_value_mark - 1;
    static bool ftlx_is_expr(i64 n) { return n <= ftlx_expr_base && n > ftlx_expr_base - 0x100000; }
    TemplateDef* ftlx_naming_ = nullptr;
    bool ftlx_inexact_ = false, ftlx_no_gt_ = false, ftlx_deeper_ = false;
    Type* ftlx_named_type();
    usize ftlx_first_ = 0, ftlx_last_ = 0;
    bool ftlx_elsewhere(usize to);
    Type* ftlx_note_auto(const DeclSpec& ds);
    std::deque<Vec<FtlxPiece>> ftlx_exprs_;
    std::map<const TemplateDef*, FtlxSignature> ftlx_signatures_;
    Vec<FtlxPiece> ftlx_unread();
    bool ftlx_mentions(usize from, usize to);
    int ftlx_param_number(u32 sym);
    Vec<FtlxPiece> ftlx_list(Tok end);
    Vec<FtlxPiece> ftlx_primary();
    Vec<FtlxPiece> ftlx_postfix();
    Vec<FtlxPiece> ftlx_unary();
    Vec<FtlxPiece> ftlx_binary(int least);
    Vec<FtlxPiece> ftlx_ternary();
    Vec<FtlxPiece> ftlx_comma();
    Vec<FtlxPiece> ftlx_concept(bool of_param);
    i64 ftlx_keep(Vec<FtlxPiece>&& s);
    bool ftlx_note_size(i64& n);
    bool ftlx_note_value(Vec<TArg>& v, bool type_param);
    Type* ftlx_note_decltype();
    void ftlx_note_constraints(TemplateDef* td);
    const FtlxSignature* ftlx_signature(TemplateDef* td);
    bool ftlx_gnu_expr(i64 id, FtlxSymbol& o);
    String ftlx_expr_key(i64 id);
    bool ftlx_gnu_dep_name(Type* t, const String& key, FtlxSymbol& o);
    bool ftlx_gnu_dep(Type* t, FtlxSymbol& o);
    bool ftlx_gnu_template(TemplateDef* td, FtlxSymbol& o);
    Type* ftlx_gnu_in_pattern_ = nullptr;
    UnorderedMap<const Func*, u32> ftlx_labels_;  // functions declared with asm("name")
    bool ftlx_gnu_expands_ = false;
    const FtlxSignature* ftlx_gnu_pattern(const Func* f);
    Func* ftlx_gnu_part(Func* f);
    void ftlx_gnu_import_split(Func* f);
    Expr* ftlx_gnu_adjusted(Var* p, SrcLoc loc);
    const FtlxVtt& ftlx_vtt_form(Type* c);
    Var* ftlx_vtt_var(Type* c);
    Var* ftlx_vtt_next();
    Expr* ftlx_vtt(Type* c, Expr* obj);
    Expr* ftlx_gnu_enter(Type* cls, Expr* self, Var* sub);
    Expr* ftlx_gnu_pass(Type* base, Expr* arg);
    Expr* ftlx_gnu_vbase(Expr* obj, const VBase& v);
    Expr* ftlx_gnu_caught(Var* p, Var* code, SrcLoc loc);
    Expr* ftlx_gnu_store(Type* c, Expr* obj);
    Func* ftlx_gnu_deleter(const FtlxTable& t, u32 at);
    Vec<FtlxWord> ftlx_gnu_words(const FtlxTable& t);
    Expr* ftlx_gnu_delete(Type* t, Var* p, Expr* old, SrcLoc loc);
