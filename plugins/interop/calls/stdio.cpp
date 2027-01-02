// stdin, stdout and stderr when there are shared libraries: another module may assign them, which the compiler can't
// see. (In a program without shared libraries src/rt does it by itself.)
namespace Ftl {
namespace {

void PluginParser::find_assigned() { Ftlx::std_assigned = Ftlx::supported && !Ftlx::dyn.none && Ftlx::dyn.active(); }

// The functions that use one of the three without naming it.
bool PluginParser::prepare_assigned() {
    // (A library has these functions from the program, or all from the system.)
    if (!Ftlx::std_assigned || Ftlx::dyn.shared || Ftlx::dyn.foreign()) return false;
    bool changed = false;
    static constexpr const char* names[][2] = {{"puts", "puts"}, {"putchar", "putchar"},
        {"putchar_unlocked", "putchar"}, {"vprintf", "vprintf"}, {"perror", "perror"}, {"putwchar", "putwchar"},
        {"putwchar_unlocked", "putwchar"}, {"vwprintf", "vwprintf"}, {"wprintf", "wprintf"}, {"getchar", "getchar"},
        {"vscanf", "vscanf"}, {"getwchar", "getwchar"}, {"getwchar_unlocked", "getwchar"}, {"vwscanf", "vwscanf"},
        {"wscanf", "wscanf"}};
    for (auto [name, own] : names) {
        Func* f = runtime_func(name);
        if (!f || !f->referenced || !f->body || f->link || f->user_def) continue;
        Func* to = rt_func("__ftl_x_a_" + String(own));
        use(to);
        if (f->ty->variadic) f->link = to;
        else forward_to(f, to);
        changed = true;
    }
    return changed;
}

// The user's printf(...) as fprintf(stdout, ...), scanf(...) as fscanf(stdin, ...).
Expr* PluginParser::assigned_stdio(StringView name, Vec<Expr*>& args, SrcLoc loc) {
    bool out = name == "printf", own = Ftlx::dyn.system;
    Override o(Ftlx::own_call, true);
    args.insert(args.begin(), call(rt_func(out ? "__ftl_x_a_out" : "__ftl_x_a_in"), {}, loc));
    if (out)
        if (Expr* e = sprintf_call(args, loc, "fprintf")) return e;
    Func* f = rt_func(own ? "__ftl_x_o_fprintf" : out ? "fprintf" : "fscanf");
    use(f);
    return call_func_args(f, args, 0, loc);
}

// printf, scanf and fprintf, which FTLC takes apart: whether another function is called, or (with nothing made) this
// one as it stands.
bool PluginParser::stdio_call(StringView name, Vec<Expr*>& args, SrcLoc loc, Expr*& made) {
    if (name == "sprintf" || name == "snprintf") return Ftlx::dyn.none || (Ftlx::dyn.system && !in_runtime() && !Ftlx::dyn.owns(name));
    if (name != "printf" && name != "scanf") return Ftlx::dyn.none || (name == "fprintf" && !Ftlx::files_apart());
    if (Ftlx::own_printf() || in_runtime()) return false;
    made = system_stdio(name, args, loc);
    return true;
}

// std::print("...", ...) and println, at the name.
Expr* PluginParser::assigned_print(StringView name, SrcLoc loc) {
    if (!Ftlx::std_assigned || !cxx() || in_runtime() || (name != "print" && name != "println")) return nullptr;
    if (peek(1).kind != Tok::LParen) return nullptr;
    Expr* str;
    if (name == "println" && peek(2).kind == Tok::RParen) {
        for (int i = 0; i < 3; ++i) next();
        str = lib_call("format", {str_literal("", loc)}, loc);
    } else if (peek(2).kind == Tok::StrLit && !(peek(2).suffix & SufWide)) {
        next();
        Vec<Expr*> a = parse_args();
        str = format_call("format", a, loc);
    } else {
        return nullptr;
    }
    return lib_call(HookId::lib_print_to,
        {call(rt_func("__ftl_x_a_out"), {}, loc), str, int_lit(name == "println", int_type)}, loc);
}

}
}
