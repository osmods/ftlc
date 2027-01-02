// Which functions and variables are the system libc's.
namespace Ftl {
namespace {

// What a compiler has built in, and compiles in place of a call: the result is the same whoever has it.
bool PluginParser::builtin_in_c(StringView n) {
    static const UnorderedSet<StringView> names = {"memcpy", "memmove", "memset", "memcmp", "memchr", "bcmp", "bzero",
        "strlen", "strcmp", "strncmp", "strcpy", "strncpy", "strcat", "strncat", "stpcpy", "strchr", "strrchr", "strstr",
        "strspn", "strcspn", "strpbrk", "abs", "labs", "llabs", "ffs", "ffsl", "ffsll"};
    return names.contains(n);
}

// What of FTLC's C library stays in the program: what is built in, and what works on FTLC's own form of a type. No
// program can name the latter with the system's headers, only FTLC's C++ library has them (std::jmp_buf).
static bool embedded(StringView n) {
    static const UnorderedSet<StringView> names = {"setjmp", "_setjmp", "sigsetjmp", "__sigsetjmp", "longjmp", "_longjmp",
        "siglongjmp", "getcontext", "setcontext", "makecontext", "swapcontext", "tcgetattr", "tcsetattr"};
    return PluginParser::builtin_in_c(n) || names.contains(n) || n.starts_with("posix_spawn") || n.starts_with("cfset")
        || n.starts_with("cfget") || n.starts_with("pthread_rwlockattr_");
}

// What the program calls through a function of rt/system.c: libc.so.6 doesn't have it, a thread has to begin with this
// module's thread-locals, or it takes a va_list, which is another one in FTLC's code.
bool PluginParser::has_wrapper(StringView n) {
    static const UnorderedSet<StringView> names = {"atexit", "at_quick_exit", "pthread_atfork", "pthread_create", "thrd_create",
        "vprintf", "vfprintf", "vdprintf", "vsprintf", "vsnprintf", "vasprintf", "vscanf", "vfscanf", "vsscanf", "vwprintf",
        "vfwprintf", "vswprintf", "vwscanf", "vfwscanf", "vswscanf", "vsyslog", "vwarn", "vwarnx", "verr", "verrx"};
    // (ARM64: other compilers' long double in memory has another format than FTLC's)
    if (Ftlx::arm64 && !Ftlx::apple && (n == "modfl" || n == "sincosl")) return true;
    // (what is built into Microsoft's compiler: rt/intrinsics_windows.c)
    if (Ftlx::windows) return n.starts_with('_') && find_runtime("__ftl_x_s_" + String(n));
    return !Ftlx::own_runtime && names.contains(n);
}

// Whether FTLC's own code, which is compiled in, uses the system's function n in place of its own. On macOS only those
// whose arguments mean the same to both: FTLC's C library has Linux's numbers and layouts there. So on Windows, where long
// has other sizes in both too.
bool PluginParser::systems_own(StringView n) {
    static const UnorderedSet<StringView> same = {"malloc", "free", "calloc", "realloc", "posix_memalign", "fopen",
        "freopen", "fdopen", "fclose", "fflush", "fread", "fwrite", "fgetc", "getc", "getchar", "ungetc", "fputc", "putc",
        "putchar", "fputs", "puts", "fgets", "getline", "getdelim", "fseek", "ftell", "rewind", "fseeko", "ftello", "feof",
        "ferror", "clearerr", "fileno", "setvbuf", "setbuf", "tmpfile", "popen", "pclose", "flockfile", "funlockfile",
        "printf", "fprintf", "scanf", "fscanf", "fgetwc", "ungetwc", "fputwc", "getenv", "setenv", "unsetenv", "exit"};
    static const UnorderedSet<StringView> microsofts = {"malloc", "realloc", "calloc", "fopen", "freopen", "fclose", "fflush", "fread",
        "fwrite", "fgetc", "getc", "ungetc", "fputc", "putc", "fputs", "fgets", "rewind", "feof", "ferror", "clearerr", "setbuf",
        "tmpfile", "getenv", "exit", "abort"};
    return Ftlx::windows ? microsofts.contains(n) : Ftlx::apple ? same.contains(n) : offers(n);
}

// f's body: a call of another function with the same parameters.
bool PluginParser::system_variadic(const Func* f) {
    if (!Ftlx::dyn.system || !f->ty->variadic || !f->c_runtime || f->user_def || in_runtime()) return false;
    const StringView n = interner().name(f->name);
    if (Ftlx::dyn.left_open()) return !n.starts_with("__ftl") && !embedded(n);
    return !n.starts_with("__ftl") && !embedded(n) && systems_own(n) && !Ftlx::dyn.owns(n);
}

void PluginParser::forward_to(Func* f, Func* to) {
    SrcLoc loc{};
    f->params.clear();
    for (Type* t : f->ty->params) f->params.push_back(new_var(0, t));
    f->locals = f->params;
    Override in_f(fn_, f);
    Vec<Expr*> args;
    for (usize i = 0; i < f->params.size(); ++i) args.push_back(cast(var_ref(f->params[i], loc), to->ty->params[i]));
    Stmt* r = mk_stmt(StmtKind::Return, loc);
    Expr* c = call(to, std::move(args), loc);
    bool none = f->ty->base->kind == TypeKind::Void;
    if (!none) r->expr = cast(c, f->ty->base);
    f->body = none ? block_of({expr_stmt(c, loc), r}, loc) : block_of({r}, loc);
    f->lazy = nullptr;
    f->user_def = true;
    ext().kept_.push_back(f);
}

// What starts the program: the system's loader jumps here. (FTLC wraps main when there are constructors to run: called
// again then.)
bool PluginParser::system_entry() {
    Func* main = statics_main_;
    for (Func* f : prog_.funcs)
        if (!main && !f->runtime && f->body && interner().name(f->name) == "main") main = f;
    if (!main || main == ext().main_) return false;
    ext().main_ = main;
    SrcLoc loc{};
    const bool fresh = !ext().begin_;
    if (fresh)
        ext().begin_ = internal_func(interner().intern("__ftlx_begin"), void_type, {ptr(long_type), ptr(void_type)});
    Func* begin = ext().begin_;
    {
        Override in_begin(fn_, begin);
        begin->body = block_of({expr_stmt(call(rt_func("__ftl_x_s_begin"),
                                              {cast(func_address(main, loc), ptr(void_type)),
                                                  var_ref(begin->params[0], loc), var_ref(begin->params[1], loc)},
                                              loc),
                                   loc)},
            loc);
    }
    if (!fresh) return true;
    Func* start = internal_func(interner().intern("__ftlx_start"), void_type, {});
    lx_.strings.emplace_back(start_code);
    usize code = lx_.strings.size() - 1;
    prog_.asm_refs[i64(code)] = {{begin, nullptr, 0, start_call, 'j'}};
    use(begin);
    start->body = asm_defined_body(start, code);
    ext().start = isize(fn_id(start));
    return true;
}

// The main thread's thread-locals: a function that destroys them, last made first, registered at the start.
// Thread-locals with a destructor: the system's threads run them at their end.
bool PluginParser::thread_exit() {
    if (!tls_lazy_ || tls_objs_.empty() || ext().thread_tls_) return false;
    ext().thread_tls_ = true;
    Override in_lazy(fn_, tls_lazy_);
    Vec<Stmt*>& list = tls_lazy_->body->list();
    list.insert(list.begin() + 1, expr_stmt(call(rt_func("__ftl_x_s_thread_tls"), {}, SrcLoc{}), SrcLoc{}));
    return true;
}

// The same where a function's own thread_local is made.
Expr* PluginParser::thread_object(SrcLoc loc) {
    return Ftlx::dyn.system && !in_runtime() ? call(rt_func("__ftl_x_s_thread_tls"), {}, loc) : nullptr;
}

void PluginParser::main_tls() {
    if (none_of(static_objs_, [](const StaticObj& so) { return so.obj->tls; })) return;
    SrcLoc loc{};
    Func* f = internal_func(interner().intern("__ftlx_main_tls"), void_type, {});
    {
        Override in_f(fn_, f);
        Var* k = new_temp(long_type, loc);
        Stmt* loop = mk_stmt(StmtKind::For, loc);
        loop->init = expr_stmt(assign(var_ref(k, loc), var_ref(static_seq_, loc)), loc);
        loop->expr = binary(ExprKind::Gt, var_ref(k, loc), int_lit(0, long_type, loc), loc);
        loop->step = incdec(var_ref(k, loc), false, false, loc);
        loop->body = mk_stmt(StmtKind::Block, loc);
        for (const StaticObj& so : static_objs_) {
            if (!so.obj->tls) continue;
            Stmt* s = mk_stmt(StmtKind::If, loc);
            s->expr = bin(ExprKind::Eq, int_type, var_ref(so.seq, loc), var_ref(k, loc));
            s->body = block_of(
                {expr_stmt(assign(var_ref(so.seq, loc), int_lit(-1, long_type, loc)), loc), destroy_var(so.obj)}, loc);
            loop->body->list().push_back(s);
        }
        f->body = block_of({loop}, loc);
    }
    Override in_init(fn_, global_init_func());
    global_init_->body->list().push_back(
        expr_stmt(call(rt_func("__ftl_x_s_main_tls"), {func_address(f, loc)}, loc), loc));
}

// The runtime's functions and variables that are now the system's.
bool PluginParser::use_system() {
    Ftlx::ProgramExt& x = ext();
    bool changed = false;
    for (usize i = 0; i < prog_.funcs.size(); ++i) {
        Func* f = prog_.funcs[i];
        if (!f->c_runtime || f->cls || x.imports.contains(f) || ext().settled_.contains(f)) continue;
        String n(interner().name(f->name));
        if (n.starts_with("__ftl_x_g_")) {
            String symbol = n.substr(10);
            if (!f->referenced) continue;
            if (!Ftlx::windows && !offers(symbol)) fatal(SrcLoc{}, "--libc=system: the system's C library has no '{}'", symbol);
            import_function(f, symbol);
            changed = true;
            continue;
        }
        if (!f->body || f->user_def || contains(ext().kept_, f)) continue;
        // (C++ knows printf and scanf by these names)
        if (n == "__ftl_printf" || n == "__ftl_scanf") n = n.substr(6);
        if (stays_own(f, n)) {
            ext().settled_.insert(f);
            changed = true;
            continue;
        }
        // (long double functions, x86-64: the system's sinl for __ftl_x87_sinl)
        if (const String plain = n.starts_with("__ftl_x87_") ? n.substr(10) : ""; plain.ends_with('l') && offers(plain)) n = plain;
        bool internal = n.starts_with("__ftl_");
        if (!n.starts_with("__ftl_x_"))
            if (Func* to = find_runtime("__ftl_x_s_" + n)) {
                ext().settled_.insert(f);
                if (f->ty->variadic) use(to), f->link = to;
                else forward_to(f, to);
                changed = true;
                continue;
            }
        // (Windows: FTLC's FILE is another one. What has none in Microsoft's library is missing in the link, by its name.)
        const bool stream = Ftlx::windows && !internal && any_of(f->ty->params, [&](Type* t) {
            return t->kind == TypeKind::Ptr && t->base->sd && interner().name(t->base->sd->name) == "__ftl_FILE";
        });
        if (!stream && (internal || embedded(n) || !systems_own(n))) {
            ext().settled_.insert(f);
            continue;
        }
        // (calls of long double functions go to FTLC's __ftl_x87_ ones. What is left are addresses, and the runtime's
        // functions of the plain names compute in double.)
        const bool in_double =
            x87_ld() && (is_ld(f->ty->base) || any_of(f->ty->params, [&](Type* t) { return is_ld(t); }));
        if (in_double && !f->referenced) continue;
        if (f->ty->variadic) {
            // Only its address is the system's: the runtime's own calls were compiled for the embedded one.
            if (func_ids_.contains(f)) import_address(f, n), changed = true;
            continue;
        }
        import_function(f, n);
        f->user_def = true;
        changed = true;
    }
    for (Var* v : ext().rt_vars_) {
        String n(interner().name(v->name));
        if (Ftlx::windows) {
            if (n != "stdin" && n != "stdout" && n != "stderr") continue;
            if (!x.var_calls.contains(v)) x.var_calls[v] = rt_func("__ftl_x_w_" + n), v->written = changed = true;
            continue;
        }
        if (Ftlx::apple) {
            if (x.var_imports.contains(v) || (n != "stdin" && n != "stdout" && n != "stderr")) continue;
            x.var_imports[v] = "__" + n + "p", v->written = changed = true;
            continue;
        }
        if (n.starts_with("__ftl") || x.var_imports.contains(v) || x.var_calls.contains(v)) continue;
        if (n == "errno" || n == "h_errno")
            x.var_calls[v] = rt_func(n == "errno" ? "__ftl_x_g___errno_location" : "__ftl_x_g___h_errno_location");
        else if (can_change(v) && offers(n)) x.var_imports[v] = n;
        else continue;
        v->written = true;
        changed = true;
    }
    return changed;
}

// The user's call of printf or scanf, which FTLC takes apart.
Expr* PluginParser::system_stdio(StringView name, Vec<Expr*>& args, SrcLoc loc) {
    if (!Ftlx::dyn.foreign() || (name == "printf" && Ftlx::dyn.owns(name))) return assigned_stdio(name, args, loc);
    Func* f = find_runtime(name);
    if (!f) f = rt(name == "printf" ? HookId::rt_printf : HookId::rt_scanf);
    use(f);
    if (f->user_def || args.empty() || (Ftlx::dyn.none && !Ftlx::dyn.unit)) return call_func_args(f, args, 0, loc);
    if (Ftlx::dyn.none && !ext().imports.contains(f)) import_address(f, String(name));
    return call_through_pointer(func_address(f, loc), visible_func_type(f), args, loc);
}

// -nostdlib. A program: entered at the user's _start, nothing of the runtime runs before it.
bool PluginParser::no_main() {
    if (prog_.roots.empty() || ext().no_libc_started_) return false;
    Func* start = nullptr;
    for (Func* f : prog_.funcs)
        if (!f->runtime && f->body && !f->cls && interner().name(f->name) == "_start") start = f;
    if (!start) fatal(SrcLoc{}, "-nostdlib: the program must define '_start'");
    use(start);
    ext().start = isize(fn_id(start));
    no_libc();
    return true;
}

// Functions of the C library that only compute stay available. The others do not exist: names them.
bool PluginParser::no_libc() {
    // (FTLC's startup code is written all the same and refers to rt_exit)
    if (!ext().no_libc_started_)
        ext().no_libc_started_ = true, forward_to(rt(HookId::rt_exit), rt_func("__ftl_x_n_exit"));
    if (Func* f = runtime_func("__ftl_pure_virtual"); f && f->referenced && !f->user_def)
        forward_to(f, rt_func("__ftl_x_n_trap"));
    UnorderedSet<const Func*> stateful = stateful_functions();
    Vec<Func*> outside;
    Vec<String> missing;
    SrcLoc at{};
    for (const Func* f : prog_.funcs) {
        if (f->runtime || !f->body || !(f->referenced || c_named(f))) continue;
        Vec<const Func*> calls;
        Vec<const Var*> vars;
        gather_uses(f->body, calls, vars);
        for (const Func* c : calls) {
            while (c->link) c = c->link;
            if (ext().imports.contains(c)) continue;
            String n(interner().name(c->name));
            if (n == "__ftl_printf" || n == "__ftl_scanf") n = n.substr(6);
            if (n.starts_with("__ftl_alloc")) n = n == "__ftl_alloc_exc" ? "throw" : "new";
            // (FTLC's wchar_t has 4 bytes, Microsoft's 2; C keeps these names for such functions)
            const bool wide = Ftlx::windows && c->c_runtime && (n.starts_with("wcs") || n.starts_with("wmem"));
            if (!(wide || stateful.contains(c)) || c->user_def || n.starts_with("__ftlx") || contains(missing, n)) continue;
            if (Ftlx::dyn.unit && c->c_runtime && !n.starts_with("__")) {
                if (Func* o = const_cast<Func*>(c); !contains(outside, o)) outside.push_back(o);
                continue;
            }
            if (missing.empty()) at = f->loc;
            missing.push_back(n);
        }
    }
    // (a .o file: the link finds them)
    for (Func* f : outside) import_function(f, symbol_of(f)), f->user_def = true;
    if (missing.empty()) return !outside.empty();
    sort(missing);
    String list;
    for (const String& n : missing) list += (list.empty() ? "'" : ", '") + n + "'";
    fatal(at, "-nostdlib: there is no C library, but the program uses {}", list);
}

}
}
