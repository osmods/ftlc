// ftlc-ext, the choice of the C library: members of Parser (included inside the class by ftlx/parser_members.inc).
    // The system's libc: ftlx/libc/system.cpp.
    bool ftlx_system_variadic(const Func* f);  // a call of it needs the arguments' types
    void ftlx_forward(Func* f, Func* to);
    bool ftlx_system_entry();
    Func *ftlx_main_ = nullptr, *ftlx_begin_ = nullptr;
    bool ftlx_system();
    void ftlx_main_tls();
    bool ftlx_thread_exit();
    bool ftlx_thread_tls_ = false;
    bool ftlx_no_libc();
    bool ftlx_no_main();
    bool ftlx_no_libc_started_ = false;
    Expr* ftlx_system_stdio(StringView name, Vec<Expr*>& args, SrcLoc loc);
    // Assigned stdin, stdout, stderr: ftlx/libc/assigned.cpp.
    bool ftlx_assigned();
    Expr* ftlx_assigned_stdio(StringView name, Vec<Expr*>& args, SrcLoc loc);
    Expr* ftlx_assigned_print(StringView name, SrcLoc loc);
    // --own: ftlx/libc/own.cpp.
    const Var* ftlx_state_of(const Func* f);
    void ftlx_own_check();
    void ftlx_own_memory();
    bool ftlx_owned(Func* f, const String& n);
    UnorderedSet<const Func*> ftlx_settled_;
    UnorderedSet<String> ftlx_math_;
public:
    static void ftlx_find_assigned();
private:
    // Complex numbers: ftlx/libc/complex.cpp.
    Func* ftlx_complex_function(StringView name, SrcLoc loc);
    Func* ftlx_builtin_function(StringView name, SrcLoc loc) {
        return name.starts_with("coro_") ? rt("__ftl_x_" + String(name)) : ftlx_complex_function(name, loc);
    }
    UnorderedMap<u32, Func*> ftlx_complex_functions_;
    const char* ftlx_cplx_name(Type* part);
    Type* ftlx_cplx_plain(Type* t);
    Type* ftlx_runtime_tag(StringView name);
    Func* ftlx_complex_long(const Func* f, SrcLoc loc);
