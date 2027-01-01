// --own=NAMES, functions that stay ftlc's with --libc=system.
namespace Ftl {
namespace {

// The variable of the runtime that ties f to the rest of ftlc's C library, or null: then f can stand alone.
const Var* PluginParser::state_of(const Func* f) {
    Vec<const Func*> todo{f};
    UnorderedSet<const Func*> seen;
    Vec<const Var*> vars;
    while (!todo.empty()) {
        const Func* g = todo.back();
        todo.pop_back();
        while (g->link) g = g->link;
        if (!g->body || !g->c_runtime || !seen.insert(g).second) continue;
        String n(interner().name(g->name));
        if (g != f) {
            // What the system or rt/system.c does instead is no concern.
            bool own = embedded(n) || Ftlx::dyn.owns(n) || n.starts_with("__ftl_");
            if (Ftlx::is_memory(n) || n.starts_with("__ftl_alloc") || (!own && offers(n))
                || find_runtime("__ftl_x_s_" + n))
                continue;
        }
        vars.clear();
        gather_uses(g->body, todo, vars);
        for (const Var* v : vars) {
            if (!v || !can_change(v)) continue;
            StringView name = interner().name(v->name);
            if (name != "errno" && name != "h_errno" && !offers(name)) return v;
        }
    }
    return nullptr;
}

// Once, before anything is imported.
void PluginParser::own_check() {
    Vec<String> names(Ftlx::dyn.own.begin(), Ftlx::dyn.own.end());
    sort(names);
    for (const String& n : names) {
        if (find_runtime("__ftl_x_o_" + n)) continue;
        if (n.starts_with("__") || !any_of(public_names, [&](const char* p) { return n == p; }))
            fatal(SrcLoc{}, "--own={}: ftlc's C library has no function '{}'", n, n);
        Func* f = embedded(n) ? nullptr : find_runtime(n);
        if (!f || !f->c_runtime || !f->body) continue;  // (nothing to do, or this program does not include its header)
        if (const Var* v = state_of(f))
            fatal(SrcLoc{},
                "--own={}: '{}' cannot be separated from the rest of the C library: it shares '{}' with other functions",
                n, n, String(interner().name(v->name)));
    }
}

// The allocator: exported, so that every library uses it.
void PluginParser::use_own_memory() {
    for (const char* name : Ftlx::memory_names) {
        Func* f = find_runtime(name);
        if (!f) f = rt_func("__ftl_x_o_" + String(name));
        if (f->user_def || any_of(prog_.funcs, [&](const Func* d) {
                return !d->runtime && d->body && c_named(d) && interner().name(d->name) == name;
            }))
            fatal(SrcLoc{}, "--own=memory: the program defines '{}' itself", String(name));
        use(f);
        ext().exports.push_back({name, fn_id(f)});
    }
    Func *me = rt_func("__ftl_me_get"), *first = rt_func("__ftl_x_o_first");
    std::swap(me->body, first->body);
    std::swap(me->locals, first->locals);
    forward_to(me, rt_func("__ftl_x_o_me"));
    for (Var* v : ext().rt_vars_)
        if (interner().name(v->name) == "__ftl_threaded") v->data() = {1, 0, 0, 0}, v->written = true;
}

// f, called n, as chosen with --own. False: not chosen.
bool PluginParser::stays_own(Func* f, const String& n) {
    if (Ftlx::dyn.own_memory && Ftlx::is_memory(n)) return true;
    if (!Ftlx::dyn.owns(n)) return false;
    if (Func* to = find_runtime("__ftl_x_o_" + n)) {
        if (f->ty->variadic) use(to), f->link = to;
        else forward_to(f, to);
    }
    return true;
}

}
}
