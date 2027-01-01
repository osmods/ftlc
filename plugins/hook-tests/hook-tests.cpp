// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

// The tests of src/plugin/hooks.h, not a plugin to use: says when FTLC calls a hook, and with what. Only for run.sh, which has its options:
//   --hook=NAME[:TEXT]  print each call of NAME (that prints TEXT), and let 'effects' below change something
//   --stop=NAME[:TEXT]  the same, and end there: what would follow needs more than a test
//   --on=TOPIC          turns a topic on; also --on=exact_words, --on=classes.overrider and two more members of a topic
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
        if (!Plugin::float128.own) Plugin::float128.own = arena().make<Ftl::Type>(*sf_type(S___ftl_f128));
        return Plugin::float128.own;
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
template <class T> constexpr T effects{};
Expr* zero(Parser& p, SrcLoc) { return PluginParser::of(p).number(0); }
template <> constexpr Plugin::Exceptions effects<Plugin::Exceptions> = {
    .number = [](Parser&, int id) { return id + 1000; },
    .may_raise = [](Parser&, const Func*) { return true; },
};
template <> constexpr Plugin::LibraryExceptions effects<Plugin::LibraryExceptions> = {
    .thrown = [](Parser& p, Var*, Ftl::Type*, SrcLoc loc) { return zero(p, loc); },
    .rethrow = zero,
    .begin_catch = zero,
    .caught = [](Parser& p, Ftl::Type* base, SrcLoc) { return PluginParser::of(p).null_of(base); },
    .end_catch = zero,
    .hold = [](Parser& p, Expr*, SrcLoc loc) { return zero(p, loc); },
    .release = [](Parser& p, Expr*, SrcLoc loc) { return zero(p, loc); },
    .held = [](Parser&, Expr* obj, SrcLoc) { return obj; },
    .rethrow_held = [](Parser& p, Expr*, Ftl::Type*, SrcLoc loc) { return zero(p, loc); },
};
template <> constexpr Plugin::Driver effects<Plugin::Driver> = {
    .options = [](Options&, i64 cxx_year) { hook_test.say("cxx_year " + std::to_string(cxx_year)); },
};
template <> constexpr Plugin::Source effects<Plugin::Source> = {
    .attribute = [](const LexResult&, StringView name, usize) -> u32 { return name == "hooked" ? 7 : 0; },
    .attributed = [](Parser&, const Func*, const StructDef*, u32, u32 v) { hook_test.say("value " + std::to_string(v)); },
};
template <> constexpr Plugin::Whole effects<Plugin::Whole> = {
    .finish = [](Parser& p) { return PluginParser::of(p).read_again(), false; },
};
template <> constexpr Plugin::Calls effects<Plugin::Calls> = {
    .target = [](Parser& p, Func* f, SrcLoc) { return PluginParser::of(p).hooked(f); },
    .make = [](Parser& p, Func* f, Vec<Expr*>&, SrcLoc) -> Expr* {
        return interner().name(f->name) == "answer" ? PluginParser::of(p).number(42) : nullptr;
    },
    .builtin = [](Parser& p, StringView name, SrcLoc) -> Expr* {
        return name == "__builtin_popcount" ? PluginParser::of(p).builtin(70) : nullptr;
    },
    .stdio = [](Parser& p, StringView, Vec<Expr*>&, SrcLoc, Expr*& made) { return made = PluginParser::of(p).number(0), true; },
};
template <> constexpr Plugin::FunctionPointers effects<Plugin::FunctionPointers> = {
    .variable = [](Parser& p, i64 id) { return PluginParser::of(p).stand_in(id); },
    .number = [](const Ftl::Program&, const Var* v) -> i64 {
        const auto f = hook_test.functions.find(v);
        return f == hook_test.functions.end() ? 0 : f->second;
    },
    .dispatcher = [](Parser& p, Func* d, Ftl::Type*, const String&, bool, const UnorderedMap<Func*, Vec<Ftl::Type*>>&) {
        return !d->body && (PluginParser::of(p).no_body(d), true);
    },
    .position = [](const IR::Module&, i64) -> i64 { return 0; },
};
template <> constexpr Plugin::ObjectLink effects<Plugin::ObjectLink> = {
    .files = [](Options&, const std::function<int(const char*, const std::function<int()>&)>&, int& status) {
        return status = 5, true;
    },
};
template <> constexpr Plugin::Classes effects<Plugin::Classes> = {
    .finish = [](Parser& p) { PluginParser::of(p).one_overrider(); },
};
template <> constexpr Plugin::Callables effects<Plugin::Callables> = {
    .value = [](Parser& p, Ftl::Type*, Ftl::Type*, i64 number) { return PluginParser::of(p).number(-number); },
};
template <> constexpr Plugin::Abi effects<Plugin::Abi> = {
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
};
template <> constexpr Plugin::Library effects<Plugin::Library> = {
    .unit = [](bool, bool, Vec<String>*, String& macros) { macros += "#define HOOKED 1\n"; },
    .owns = [](const Parser& p, const Entry* e) {
        return e && e->kind == EntryKind::Func && static_cast<const Func*>(e->p)->runtime && !static_cast<const PluginParser&>(p).in_runtime();
    },
    .beside = [](Parser&, Func* f, const Entry&) { return f; },
};
template <> constexpr Plugin::Float128 effects<Plugin::Float128> = {
    .type = [](Parser& p) { return PluginParser::of(p).own_float128(); },
};

// A hook that isn't watched does what it does without a plugin; those that have to be there have their effect, or return null.
template <class T, auto M, bool must, class R, class... A> struct WatchedCall {
    static inline String name;
    static R call(A... a) {
        static bool inside;  // (printing a type may ask the hook again)
        const bool watched = !inside && hook_test.watched(name);
        Override now(inside, true);
        if (String args; watched) (show(args, a), ...), hook_test.called(name, args);
        if (constexpr auto effect = (effects<T>.*M).f; effect && (watched || must)) return effect(a...);
        if constexpr (!std::is_void_v<R>) return R{};
    }
};
template <class T, auto M, class F> struct Watched;
template <class T, auto M, class R, class... A> struct Watched<T, M, Plugin::Hook<R(A...)>> : WatchedCall<T, M, false, R, A...> {};
template <class T, auto M, class R, class... A> struct Watched<T, M, Plugin::Must<R(A...)>> : WatchedCall<T, M, true, R, A...> {};
#define TOPIC(NAME, TYPE) using T = Plugin::TYPE; T& t = h.NAME; const String topic = #NAME ".";
#define HOOK(NAME) Watched<T, &T::NAME, decltype(T::NAME)>::name = topic + #NAME, t.NAME = Watched<T, &T::NAME, decltype(T::NAME)>::call;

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
    const Pair<const char*, bool*> topics[] = {
        {"function_pointers", &Plugin::function_pointers.on}, {"shared", &Plugin::shared.on}, {"objects", &Plugin::objects.on},
        {"names", &Plugin::names.on}, {"instantiation", &Plugin::instantiation.on}, {"classes", &Plugin::classes.on},
        {"callables", &Plugin::callables.on}, {"exceptions", &Plugin::exceptions.on}, {"abi", &Plugin::abi.on},
        {"member_pointers", &Plugin::member_pointers.on}, {"library", &Plugin::library.on}, {"library_exceptions", &Plugin::library_exceptions.on},
        {"float128", &Plugin::float128.on},
        {"whole.other_malloc", &Plugin::whole.other_malloc},
    };
    for (const auto& [name, on] : topics)
        if (a.substr(5) == name) *on = true;
    if (a == "--on=whole.image_headers") Plugin::whole.image_headers = 1;
    return true;
}

Plugin::Hooks watched_hooks() {
    Plugin::Hooks h;
    h.driver.option = hook_option;
    {
        TOPIC(driver, Driver)
        t.on = true;
        HOOK(options)
        HOOK(flags)
        HOOK(key)
    }
    {
        TOPIC(source, Source)
        t.on = true;
        HOOK(tokens)
        HOOK(attribute)
        HOOK(attributed)
    }
    {
        TOPIC(whole, Whole)
        t.on = true;
        HOOK(finish)
        HOOK(finished)
        HOOK(start_code)
        HOOK(globals)
        HOOK(functions)
        HOOK(link)
        HOOK(code)
        HOOK(image)
    }
    {
        TOPIC(calls, Calls)
        t.on = true;
        HOOK(target)
        HOOK(make)
        HOOK(builtin)
        HOOK(stdio)
    }
    {
        TOPIC(function_pointers, FunctionPointers)
        HOOK(put)
        HOOK(variable)
        HOOK(number)
        HOOK(dispatcher)
        HOOK(call_variadic)
        HOOK(next_argument)
        HOOK(address)
        HOOK(constant_load)
        HOOK(position)
    }
    {
        TOPIC(shared, Shared)
        HOOK(declared)
        HOOK(elsewhere)
        HOOK(address)
        HOOK(live)
        HOOK(thread_local_call)
        HOOK(stays_call)
    }
    {
        TOPIC(objects, Objects)
        HOOK(write)
    }
    {
        TOPIC(object_link, ObjectLink)
        t.on = true;
        HOOK(files)
    }
    {
        TOPIC(names, Names)
        HOOK(type)
        HOOK(inline_member)
        HOOK(static_member)
        HOOK(function_instance)
        HOOK(variable_instance)
        HOOK(constant_instance)
        HOOK(constant_object)
        HOOK(specialized)
        HOOK(late_value)
        HOOK(type_info)
    }
    {
        TOPIC(instantiation, Instantiation)
        HOOK(declaration)
        HOOK(function)
        HOOK(instance)
        HOOK(specialization)
        HOOK(asked)
        HOOK(asked_member)
    }
    {
        TOPIC(classes, Classes)
        HOOK(store)
        HOOK(place)
        HOOK(finish)
    }
    {
        TOPIC(callables, Callables)
        HOOK(value)
        HOOK(entry)
    }
    {
        TOPIC(exceptions, Exceptions)
        HOOK(alloc)
        HOOK(number)
        HOOK(may_raise)
        HOOK(current)
        HOOK(finish)
    }
    {
        TOPIC(abi, Abi)
        HOOK(place_virtual_bases)
        HOOK(primary_base)
        HOOK(new_slot)
        HOOK(virtual_base)
        HOOK(pass_tables)
        HOOK(enter_tables)
        HOOK(part)
        HOOK(adjusted_this)
        HOOK(caught_base)
        HOOK(type_id)
        HOOK(delete_object)
        HOOK(static_guard)
        HOOK(labelled)
    }
    {
        TOPIC(member_pointers, MemberPointers)
        HOOK(inside)
        HOOK(nulls)
        HOOK(put)
        HOOK(call)
        HOOK(cast)
        HOOK(load)
        HOOK(store)
        HOOK(set_null)
    }
    {
        TOPIC(exact_words, ExactWords)
        HOOK(lost)
        HOOK(decltype_)
        HOOK(array_size)
        HOOK(argument)
        HOOK(auto_)
        HOOK(constraints)
    }
    {
        TOPIC(library, Library)
        HOOK(opened)
        HOOK(unit)
        HOOK(predefined)
        HOOK(builtin_function)
        HOOK(owns)
        HOOK(beside)
        HOOK(coroutine_handle)
        HOOK(ordering_kind)
        HOOK(ordering_in)
        HOOK(ordering_out)
    }
    {
        TOPIC(library_exceptions, LibraryExceptions)
        HOOK(thrown)
        HOOK(rethrow)
        HOOK(begin_catch)
        HOOK(caught)
        HOOK(end_catch)
        HOOK(hold)
        HOOK(release)
        HOOK(held)
        HOOK(rethrow_held)
        HOOK(bad_typeid)
    }
    {
        TOPIC(complex_types, ComplexTypes)
        t.on = true;
        HOOK(is)
        HOOK(type)
        HOOK(make)
        HOOK(convert)
        HOOK(function)
    }
    {
        TOPIC(float128, Float128)
        HOOK(type)
        HOOK(retyped)
    }
    return h;
}
const Plugin::Hooks test_hooks = watched_hooks();

bool hook_on(StringView name) { return any_of(hook_test.on, [&](const String& s) { return s == name; }); }

// --on=exact_words: the template 'exact' is read once more.
void PluginParser::read_again() {
    auto* td = static_cast<TemplateDef*>(hook_on("exact_words") ? named("exact", EntryKind::Template) : nullptr);
    if (!td || std::exchange(hook_test.done, true)) return;
    Override naming(Plugin::exact_words.on, td);
    build_pattern(td);
}
// --on=classes.overrider: the call in a table of 'whole' that goes to its function.
void PluginParser::one_overrider() {
    auto* c = static_cast<Ftl::Type*>(hook_on("classes.overrider") ? named("whole", EntryKind::Type) : nullptr);
    if (!c || std::exchange(hook_test.done, true)) return;
    Func* f = c->sd->vtable[0];
    const Plugin::Overrider one{c, f, c->sd->vbases[0].offset, 0};
    Override overrider(Plugin::classes.overrider, &one);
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
