// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

// The tests of src/plugin/hooks.h, not a plugin to use: says when FTLC calls a hook, and with what. Only for run.sh, which has its options:
//   --hook=NAME[:TEXT]  print each call of NAME (that prints TEXT), and let 'effects' below change something
//   --stop=NAME[:TEXT]  the same, and end there: what would follow needs more than a test
//   --on=SWITCH         a variable of Ftl::Plugin
#pragma once
#include <type_traits>
#include <utility>

namespace Ftl {
namespace {

struct PluginParser : Parser {
    static PluginParser& of(Parser& p) { return static_cast<PluginParser&>(p); }
    Expr* number(i64 n) { return int_lit(n, int_type); }
    Expr* part_at(Expr* obj, u32 offset, Ftl::Type* t) { return member(obj, offset, t); }
    Expr* null_of(Ftl::Type* t) { return cast(int_lit(0, long_type), ptr(t)); }
    void no_body(Func* f) { f->body = block_of({}, {}); }
    Ftl::Type* own_float128() {
        if (!Plugin::float128) Plugin::float128 = arena().make<Ftl::Type>(*sf_type(S___ftl_f128));
        return Plugin::float128;
    }
    Expr* builtin(i64 n) { return next(), parse_args(), number(n); }
    Func* hooked(Func* f) {
        const Entry* e = f->runtime ? nullptr : lookup(interner().intern(String(interner().name(f->name)) + "_hooked"));
        return e && e->kind == EntryKind::Func ? static_cast<Func*>(e->p) : f;
    }
    void* named(StringView name, EntryKind k) {
        const Entry* e = lookup(interner().intern(name));
        return e && e->kind == k ? e->p : nullptr;
    }
    void read_again();
    void one_overrider();
    Var* stand_in(i64 id);
};

struct HookTest {
    struct Watch { String name, text; bool stop; };
    Vec<Watch> watches;
    Vec<String> said, on;
    UnorderedMap<const Var*, i64> functions;  // of function_var
    bool done = false;
    bool watched(StringView name) const { return any_of(watches, [&](const Watch& w) { return w.name == name; }); }
    void say(const String& line) {
        if (any_of(said, [&](const String& s) { return s == line; })) return;
        said.push_back(line), std::puts(line.c_str()), std::fflush(stdout);
    }
    void called(StringView name, const String& args) {
        for (const Watch& w : watches)
            if (w.name == name && args.find(w.text) != String::npos) {
                say(String(name) + args);
                if (w.stop) _exit(0);
            }
    }
} hook_test;

template <class T> void show(String& o, const T& v) {
    auto name = [&](u32 sym) { o += " ", o += interner().name(sym); };
    if constexpr (std::is_same_v<T, bool>) o += v ? " true" : " false";
    else if constexpr (std::is_same_v<T, String> || std::is_same_v<T, StringView>) o += " ", o += v;
    else if constexpr (std::is_pointer_v<T>) {
        using P = std::remove_cv_t<std::remove_pointer_t<T>>;
        if (!v) o += " -";
        else if constexpr (std::is_same_v<P, char>) o += " ", o += v;
        else if constexpr (std::is_same_v<P, Ftl::Type>) o += " " + Types::display(v);
        else if constexpr (std::is_same_v<P, Expr>) o += " (" + (v->ty ? Types::display(v->ty) : String()) + ")";
        else if constexpr (std::is_same_v<P, Func> || std::is_same_v<P, Var> || std::is_same_v<P, StructDef>
                           || std::is_same_v<P, TemplateDef>) name(v->name);
        else if constexpr (std::is_same_v<P, Entry>) v->kind == EntryKind::Func ? name(static_cast<Func*>(v->p)->name) : void();
    }
}

// What a hook does here besides being printed, and only if it is watched.
constexpr Plugin::Hooks effects = {
    .options = [](Options&) { hook_test.say("cxx_year " + std::to_string(Plugin::cxx_year)); },
    .attribute = [](const LexResult&, StringView name, usize) -> u32 { return name == "hooked" ? 7 : 0; },
    .attributed = [](Parser&, const Func*, const StructDef*, u32, u32 v) { hook_test.say("value " + std::to_string(v)); },
    .function_var = [](Parser& p, i64 id) { return PluginParser::of(p).stand_in(id); },
    .function_of = [](const Ftl::Program&, const Var* v) -> i64 {
        const auto f = hook_test.functions.find(v);
        return f == hook_test.functions.end() ? 0 : f->second;
    },
    .call = [](Parser& p, Func* f, Vec<Expr*>&, SrcLoc) -> Expr* {
        return interner().name(f->name) == "answer" ? PluginParser::of(p).number(42) : nullptr;
    },
    .callee = [](Parser& p, Func* f, SrcLoc) { return PluginParser::of(p).hooked(f); },
    .builtin = [](Parser& p, StringView name, SrcLoc) -> Expr* {
        return name == "__builtin_popcount" ? PluginParser::of(p).builtin(70) : nullptr;
    },
    .stdio = [](Parser& p, StringView, Vec<Expr*>&, SrcLoc, Expr*& made) { return made = PluginParser::of(p).number(0), true; },
    .dispatcher = [](Parser& p, Func* d, Ftl::Type*, const String&, bool, const UnorderedMap<Func*, Vec<Ftl::Type*>>&) {
        return !d->body && (PluginParser::of(p).no_body(d), true);
    },
    .finish_classes = [](Parser& p) { PluginParser::of(p).one_overrider(); },
    .exc_number = [](Parser&, int id) { return id + 1000; },
    .may_raise = [](Parser&, const Func*) { return true; },
    .callable = [](Parser& p, Ftl::Type*, Ftl::Type*, i64 number) { return PluginParser::of(p).number(-number); },
    .place_virtual_bases = [](Parser&, Ftl::Type* cls, u32& align, u32, u32) {
        u32 end = cls->sd->nvsize = cls->sd->dsize;
        for (VBase& v : cls->sd->vbases) {
            v.offset = (end + v.ty->align - 1) / v.ty->align * v.ty->align;
            end = v.offset + v.ty->size, align = max(align, v.ty->align);
        }
        return end;
    },
    .virtual_base = [](Parser& p, Expr* obj, const VBase& v) { return PluginParser::of(p).part_at(obj, v.offset, v.ty); },
    .delete_object = [](Parser&, Ftl::Type*, Var*, Expr* usual, SrcLoc) { return usual; },
    .float128_type = [](Parser& p) { return PluginParser::of(p).own_float128(); },
    .unit = [](bool, bool, Vec<String>*, String& macros) { macros += "#define HOOKED 1\n"; },
    .of_library = [](const Parser& p, const Entry* e) {
        return e && e->kind == EntryKind::Func && static_cast<const Func*>(e->p)->runtime && !static_cast<const PluginParser&>(p).in_runtime();
    },
    .beside_library = [](Parser&, Func* f, const Entry&) { return f; },
    .exc_thrown = [](Parser& p, Var*, Ftl::Type*, SrcLoc) { return PluginParser::of(p).number(0); },
    .exc_rethrow = [](Parser& p, SrcLoc) { return PluginParser::of(p).number(0); },
    .exc_count = [](Parser& p, Expr*, bool, SrcLoc) { return PluginParser::of(p).number(0); },
    .exc_begin_catch = [](Parser& p, SrcLoc) { return PluginParser::of(p).number(0); },
    .exc_end_catch = [](Parser& p, SrcLoc) { return PluginParser::of(p).number(0); },
    .exc_caught = [](Parser& p, Ftl::Type* base, SrcLoc) { return PluginParser::of(p).null_of(base); },
    .exc_held = [](Parser&, Expr* obj, SrcLoc) { return obj; },
    .finish = [](Parser& p) { return PluginParser::of(p).read_again(), false; },
    .link_objects = [](Options&, const std::function<int(const char*, const std::function<int()>&)>&, int& status) {
        return status = 5, true;
    },
    .function_at = [](const IR::Module&, i64) -> i64 { return 0; },
};

// A hook that isn't watched does what it does without a plugin; those that have to be there return null.
template <auto M, class F> struct Watched;
template <auto M, class R, class... A> struct Watched<M, R (*)(A...)> {
    static inline const char* name;
    static R call(A... a) {
        static bool inside;  // (printing a type may ask the hook again)
        const bool watched = !inside && hook_test.watched(name);
        Override now(inside, true);
        if (String args; watched) (show(args, a), ...), hook_test.called(name, args);
        constexpr auto effect = effects.*M, usual = Plugin::Hooks{}.*M;
        if (effect && (watched || !usual)) return effect(a...);
        if (usual) return usual(a...);
        if constexpr (!std::is_void_v<R>) return R{};
    }
};
#define HOOK(NAME)                                                                             \
    Watched<&Plugin::Hooks::NAME, decltype(Plugin::Hooks::NAME)>::name = #NAME;                \
    h.NAME = Watched<&Plugin::Hooks::NAME, decltype(Plugin::Hooks::NAME)>::call;
#define HOOKS(X)                                                                                                       \
    X(options) X(flags) X(key) X(tokens) X(attribute) X(attributed) X(declared) X(elsewhere) X(put_function)           \
    X(function_var) X(function_of) X(call) X(callee) X(builtin) X(stdio) X(complex) X(complex_type) X(complex_make)    \
    X(to_complex) X(complex_function) X(call_variadic) X(next_argument) X(dispatcher) X(named) X(member) X(instance)   \
    X(specialized) X(late_value) X(type_info) X(instantiate) X(instantiate_function) X(instantiate_template)           \
    X(instantiated) X(store_class) X(class_place) X(finish_classes) X(exc_alloc) X(exc_number) X(exc_current)          \
    X(exc_finish) X(may_raise) X(callable) X(callable_entry) X(place_virtual_bases) X(primary_base) X(new_slot)        \
    X(virtual_base) X(pass_tables) X(enter_tables) X(part) X(adjusted_this) X(type_id) X(delete_object) X(caught_base) \
    X(static_guard) X(labelled) X(has_member_pointer) X(member_nulls) X(member_data) X(member_call) X(member_cast)     \
    X(load_member) X(store_member) X(null_members) X(float128_type) X(retyped) X(exact_decltype) X(exact_size)         \
    X(exact_value) X(exact_auto) X(exact_constraints) X(unit) X(predefined) X(std_handle) X(ordering_kind)             \
    X(ordering_in) X(ordering_out) X(builtin_function) X(of_library) X(beside_library) X(exc_thrown) X(exc_rethrow)    \
    X(exc_count) X(exc_begin_catch) X(exc_end_catch) X(exc_caught) X(exc_held) X(exc_rethrow_held) X(exc_bad_typeid)   \
    X(finished) X(start_code) X(finish) X(globals) X(functions) X(global_addr) X(function_addr) X(constant_load)       \
    X(object) X(link_objects) X(link) X(code) X(thread_local_call) X(stays_call) X(live) X(image) X(function_at)

bool hook_option(Options&, int, char** argv, int& i) {
    const StringView a = argv[i];
    const bool stop = a.starts_with("--stop=");
    if (stop || a.starts_with("--hook=")) {
        const StringView w = a.substr(7);
        const usize colon = w.find(':');
        hook_test.watches.push_back({String(w.substr(0, colon)), colon == StringView::npos ? String() : String(w.substr(colon + 1)), stop});
        return true;
    }
    if (!a.starts_with("--on=")) return false;
    hook_test.on.push_back(String(a.substr(5)));
    bool* const flags[] = {&Plugin::fn_addresses, &Plugin::dynamic_image, &Plugin::class_tables, &Plugin::itanium,
        &Plugin::other_std, &Plugin::objects, &Plugin::other_malloc};
    const char* const names[] = {"fn_addresses", "dynamic_image", "class_tables", "itanium", "other_std", "objects", "other_malloc"};
    for (usize k = 0; k < 7; ++k)
        if (a.substr(5) == names[k]) *flags[k] = true;
    if (a == "--on=image_headers") Plugin::image_headers = 1;
    return true;
}

Plugin::Hooks watched_hooks() {
    Plugin::Hooks h;
    h.option = hook_option;
    HOOKS(HOOK)
    return h;
}
const Plugin::Hooks test_hooks = watched_hooks();

bool hook_on(StringView name) { return any_of(hook_test.on, [&](const String& s) { return s == name; }); }

// --on=naming: the template 'exact' is read once more.
void PluginParser::read_again() {
    auto* td = static_cast<TemplateDef*>(hook_on("naming") ? named("exact", EntryKind::Template) : nullptr);
    if (!td || std::exchange(hook_test.done, true)) return;
    Override naming(Plugin::naming, td);
    build_pattern(td);
}
// --on=overrider: the call in a table of 'whole' that goes to its function.
void PluginParser::one_overrider() {
    auto* c = static_cast<Ftl::Type*>(hook_on("overrider") ? named("whole", EntryKind::Type) : nullptr);
    if (!c || std::exchange(hook_test.done, true)) return;
    Func* f = c->sd->vtable[0];
    const Plugin::Overrider one{c, f, c->sd->vbases[0].offset, 0};
    Override overrider(Plugin::overrider, &one);
    build_dispatcher(f, dispatcher_of(f));
    hook_test.say("overrider of " + String(interner().name(c->sd->name)));
}
Var* PluginParser::stand_in(i64 id) {
    Var* v = new_global("hooked_function", long_type);
    hook_test.functions[v] = id;
    return v;
}

}
}

FTLC_PLUGIN({.name = "hooks", .hooks = &Ftl::test_hooks})
