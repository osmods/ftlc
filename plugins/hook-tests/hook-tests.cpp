// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

// The tests of src/plugin/hooks.h, not a plugin to use: says when FTLC calls a hook, and with what. Only for run.sh, which has its options:
//   --hook=NAME[:TEXT]  print each call of NAME (that prints TEXT), and let 'effects' below change something
//   --stop=NAME[:TEXT]  the same, and end there: what would follow needs more than a test
//   --without=classes.store  leaves that hook out
//   --on=TOPIC          turns a topic on; also --on=exact_words, --on=classes.overrider and two more members of a topic
#pragma once
#include <type_traits>
#include <utility>

namespace Ftl {
namespace IR {
namespace {
struct PluginLowerer : Lowerer {
    static Inst* number(Lowerer& l, i64 n) { return static_cast<PluginLowerer&>(l).iconst(n, Ty::I64); }
    // member_pointers. In memory one to data is the offset, and -1 is null; one to a function is the address and what to add to
    // 'this'. FTLC's form of the first is the offset + 1; the second is one number here, with what to add in its upper half.
    static Inst* load_member(Lowerer& lowerer, const Type* t, Inst* addr) {
        auto& l = static_cast<PluginLowerer&>(lowerer);
        Inst* word = l.load(Types::long_type, addr);
        if (!t->is_ptr()) return l.emit(Op::Add, Ty::I64, {word, number(l, 1)});
        Inst* add = l.emit(Op::Shl, Ty::I64, {l.load(Types::long_type, l.offset(addr, 8)), number(l, 32)});
        return l.emit(Op::Or, Ty::I64, {word, add});
    }
    static void store_member(Lowerer& lowerer, const Type* t, Inst* addr, Inst* v) {
        auto& l = static_cast<PluginLowerer&>(lowerer);
        if (!t->is_ptr()) return l.store(Types::long_type, addr, l.emit(Op::Sub, Ty::I64, {v, number(l, 1)}));
        l.store(Types::long_type, addr, l.emit(Op::And, Ty::I64, {v, number(l, 0xffffffff)}));
        l.store(Types::long_type, l.offset(addr, 8), l.emit(Op::Sar, Ty::I64, {v, number(l, 32)}));
    }
    static void store_null(Lowerer& lowerer, Inst* addr, u32 at) {
        auto& l = static_cast<PluginLowerer&>(lowerer);
        l.store(Types::long_type, l.offset(addr, at), number(l, -1));
    }
};
}
}
namespace {

struct PluginParser : Parser {
    static PluginParser& of(Parser& p) { return static_cast<PluginParser&>(p); }
    Expr* number(i64 n) { return int_lit(n, int_type); }
    Expr* part_at(Expr* obj, u32 offset, Ftl::Type* t) { return member(obj, offset, t); }
    Expr* null_of(Ftl::Type* t) { return cast(int_lit(0, long_type), ptr(t)); }
    Ftl::Type* own_float128() {
        if (!Plugin::float128.own) {
            Ftl::Type* t = Plugin::float128.own = arena().make<Ftl::Type>(*sf_type(S___ftl_f128));
            t->sd = arena().make<StructDef>(*t->sd);
        }
        return Plugin::float128.own;
    }
    Expr* builtin(SrcLoc loc) {
        if (lx_.lib_load) demand_records(interner().intern("__ftl_hook_tests"));  // (rt/hooked.c)
        return next(), parse_args(), rt_call("__ftl_hook_tests", {}, loc);
    }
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
    // (below: small ways of their own to do what a topic is for)
    Expr* op(ExprKind k, Expr* a, Expr* b) { return bin(k, k == ExprKind::Eq ? int_type : long_type, a, b); }
    Expr* word_at(Expr* address) { return deref(cast(address, ptr(long_type)), {}); }
    Expr* address_of(Var* v) { return cast(addr_of(var_ref(v, {})), long_type); }
    Expr* own_call(StringView name, Vec<Expr*> args) {
        return call(static_cast<Func*>(named(name, EntryKind::Func)), std::move(args), {});
    }
    Stmt* when_then(Expr* cond, Stmt* then);
    Stmt* returned_call(Func* d, Func* f, usize from, usize to);
    void put_word(Var* in, u32 offset, i64 word);
    bool choose_by_address(Func* d, const String& key, const UnorderedMap<Func*, Vec<Ftl::Type*>>& via_base);
    Expr* every_second(Expr* ap, i64 step);
    Expr* own_memory(Var* p);
    void other_current();
    void own_matching();
    Var* table_of(Ftl::Type* cls, u32 word);
    Expr* store_tables(Ftl::Type* cls, Expr* obj);
    Expr* place_from(Ftl::Type* from, Var* p);
    void choose_by_table();
    void own_numbers(Func* d, Stmt* body);
    Expr* part_of(Expr* address, ExprKind k, i64 n) { return op(k, address, int_lit(n, long_type)); }
    Expr* comma_of(Expr* a, Expr* b) { return comma(a, b); }
    Expr* variable(StringView name);
    Expr* throw_again() {
        Expr* object = assign(var_ref(exc_obj_, {}), var_ref(exc_hobj_, {}));
        return marked("again", comma(object, assign(var_ref(exc_type_, {}), var_ref(exc_htype_, {}))));
    }
    Expr* caught_other(Ftl::Type* base) {
        return variable("other") ? cast(addr_of(variable("other")), ptr(base)) : null_of(base);
    }
    Expr* marked(StringView name, Expr* e);
    Expr* caught_part(Var* p, Var* code);
    Expr* adjusted(Var* p);
    Expr* same_bits(Expr* e, Ftl::Type* t) { return deref(cast(addr_of(e->is_lvalue() ? e : materialize(e)), ptr(t)), {}); }
    Expr* null_members(Expr* obj);
    void member_call(Expr* bound, Ftl::Type* t);
    Expr* member_cast(Expr* e, Ftl::Type* to, i64 delta);
};
// The places of the pointers to data members in a t.
template <class F> void each_member_pointer(const Ftl::Type* t, u32 at, const F& f) {
    if (t->kind == TypeKind::Array) {
        for (i64 i = 0; i < t->count; ++i) each_member_pointer(t->base, at + u32(i) * t->base->size, f);
    } else if (t->mem_of && !t->is_ptr()) {
        f(at);
    } else if (t->is_struct()) {
        for (const BaseSpec& b : t->sd->bases) each_member_pointer(b.ty, at + b.offset, f);
        for (const Field& m : t->sd->fields) each_member_pointer(m.ty, at + m.offset, f);
    }
}

struct HookTest {
    struct Watch { String name, text; bool stop; };
    Vec<Watch> watches;
    Vec<String> said, on;
    UnorderedMap<const Var*, i64> functions;  // of function_pointers.variable
    UnorderedMap<Func*, usize> chosen;        // how many functions a dispatcher chooses from
    struct Table { Ftl::Type* cls; u32 word; Var* var; };
    Vec<Table> tables;  // of classes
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
constexpr i64 address_of_function(i64 id) { return 0x100000 + 16 * id; }  // function_pointers: what stands for the address here
constexpr i64 own_number = 1000;                                         // what exceptions and callables add to FTLC's numbers
Expr* zero(Parser& p, SrcLoc) { return PluginParser::of(p).number(0); }
template <> constexpr Plugin::Exceptions effects<Plugin::Exceptions> = {
    .alloc = [](Parser& p, Var* v, Ftl::Type*, SrcLoc) { return PluginParser::of(p).own_memory(v); },
    .number = [](Parser&, int id) { return int(id + own_number); },
    .may_raise = [](Parser&, const Func* f) { return interner().name(f->name) != "quiet"; },  // (not true, so that it shows)
    .current = [](Parser& p) { PluginParser::of(p).other_current(); },
    .finish = [](Parser& p) { PluginParser::of(p).own_matching(); },
};
template <> constexpr Plugin::LibraryExceptions effects<Plugin::LibraryExceptions> = {
    .thrown = [](Parser& p, Var*, Ftl::Type*, SrcLoc loc) { return PluginParser::of(p).marked("thrown", zero(p, loc)); },
    .rethrow = [](Parser& p, SrcLoc) { return PluginParser::of(p).throw_again(); },
    .begin_catch = [](Parser& p, SrcLoc loc) { return PluginParser::of(p).marked("begun", zero(p, loc)); },
    .caught = [](Parser& p, Ftl::Type* base, SrcLoc) { return PluginParser::of(p).caught_other(base); },
    .end_catch = [](Parser& p, SrcLoc loc) { return PluginParser::of(p).marked("ended", zero(p, loc)); },
    .hold = [](Parser& p, Expr*, SrcLoc loc) { return zero(p, loc); },
    .release = [](Parser& p, Expr*, SrcLoc loc) { return zero(p, loc); },
    .held = [](Parser&, Expr* obj, SrcLoc) { return obj; },
    .rethrow_held = [](Parser& p, Expr*, Ftl::Type*, SrcLoc loc) { return zero(p, loc); },
};
template <> constexpr Plugin::Driver effects<Plugin::Driver> = {
    .options = [](Options&, i64 cxx_year) { hook_test.say("cxx_year " + std::to_string(cxx_year)); },
    .key = [](Hasher& h) { h.field(String(std::getenv("HOOK_KEY") ? std::getenv("HOOK_KEY") : "")); },
};
template <> constexpr Plugin::Source effects<Plugin::Source> = {
    .tokens = [](LexResult& lx, usize from, bool) {  // a function in front of the program; '* hooked' is marked
        for (usize k = from + 1; k < lx.tokens.size(); ++k)
            if (const Token& t = lx.tokens[k]; t.kind == Tok::Ident && lx.tokens[k - 1].kind == Tok::Star && interner().name(t.sym) == "hooked")
                lx.tokens[k - 1].suffix = 1;
        LexResult own;
        lex("static inline int from_hook_tests() { return 71; }", own);
        own.tokens.pop_back();  // (the end)
        for (Token& t : own.tokens) t.line = lx.tokens[from].line, t.col = lx.tokens[from].col;
        lx.tokens.insert(lx.tokens.begin() + from, own.tokens.begin(), own.tokens.end());
        lx.marks.begin = lx.marks.end = 0;
        for (auto& p : lx.pragma_targets)
            if (p.first >= from) p.first += u32(own.tokens.size());
    },
    .number = [](StringView n) { return n.ends_with("hooked") ? String(n.substr(0, n.size() - 6)) + "ull" : String(); },
    .attribute = [](const LexResult&, StringView name, usize) -> u32 { return name == "hooked" ? 7 : 0; },
    .attributed = [](Parser&, const Func*, const StructDef*, u32, u32 v) { hook_test.say("value " + std::to_string(v)); },
    .pointer = [](Parser&, Ftl::Type* to) { return to; },
};
template <> constexpr Plugin::Whole effects<Plugin::Whole> = {
    .finish = [](Parser& p) { return PluginParser::of(p).read_again(), false; },
};
template <> constexpr Plugin::Calls effects<Plugin::Calls> = {
    .target = [](Parser& p, Func* f, SrcLoc) { return PluginParser::of(p).hooked(f); },
    .make = [](Parser& p, Func* f, Vec<Expr*>&, SrcLoc) -> Expr* {
        return interner().name(f->name) == "answer" ? PluginParser::of(p).number(42) : nullptr;
    },
    .builtin = [](Parser& p, StringView name, SrcLoc loc) -> Expr* {
        return name == "__builtin_popcount" ? PluginParser::of(p).builtin(loc) : nullptr;
    },
    .stdio = [](Parser& p, StringView, Vec<Expr*>&, SrcLoc, Expr*& made) { return made = PluginParser::of(p).number(0), true; },
};
template <> constexpr Plugin::FunctionPointers effects<Plugin::FunctionPointers> = {
    .put = [](Parser& p, Var* in, u32 offset, i64 id) { PluginParser::of(p).put_word(in, offset, address_of_function(id)); },
    .variable = [](Parser& p, i64 id) { return PluginParser::of(p).stand_in(id); },
    .number = [](const Ftl::Program&, const Var* v) -> i64 {
        const auto f = hook_test.functions.find(v);
        return f == hook_test.functions.end() ? 0 : f->second;
    },
    .dispatcher = [](Parser& p, Func* d, Ftl::Type*, const String& key, bool,
                     const UnorderedMap<Func*, Vec<Ftl::Type*>>& via_base) {
        return PluginParser::of(p).choose_by_address(d, key, via_base);
    },
    .call_variadic = [](Parser& p, Expr*, Ftl::Type*, Vec<Expr*>& args, SrcLoc) {
        return PluginParser::of(p).own_call("variadic", args);
    },
    .next_argument = [](Parser& p, Expr* ap, Ftl::Type*, i64 step, SrcLoc) { return PluginParser::of(p).every_second(ap, step); },
    .address = [](IR::Lowerer& l, i64 id, const Ftl::Type*) { return IR::PluginLowerer::number(l, address_of_function(id)); },
    // (not true of the variable 'changing', so that the test can see it)
    .constant_load = [](const IR::Module& m, const IR::Inst* i) {
        return i->ops[0]->op == IR::Op::GlobalAddr && m.globals[usize(i->ops[0]->imm)].name == "changing";
    },
    .position = [](const IR::Module&, i64 id) { return 32 * id; },
};
template <> constexpr Plugin::ObjectLink effects<Plugin::ObjectLink> = {
    .files = [](Options&, const std::function<int(const char*, const std::function<int()>&)>&, int& status) {
        return status = 5, true;
    },
};
template <> constexpr Plugin::Shared effects<Plugin::Shared> = {
    .plan = [](const IR::Module&, Plugin::MachImage& x) { x.sections = {{"__mine", x.Data, 0}}; },
    .section = [](const IR::Module& m, i32 global) { return u32(m.globals[global].name == "mine"); },
};
template <> constexpr Plugin::Classes effects<Plugin::Classes> = {
    .store = [](Parser& p, Ftl::Type* cls, Expr* obj) { return PluginParser::of(p).store_tables(cls, obj); },
    .place = [](Parser& p, Ftl::Type* from, Var* v, SrcLoc) { return PluginParser::of(p).place_from(from, v); },
    .finish = [](Parser& p) { PluginParser::of(p).one_overrider(), PluginParser::of(p).choose_by_table(); },
};
template <> constexpr Plugin::Callables effects<Plugin::Callables> = {
    .value = [](Parser& p, Ftl::Type*, Ftl::Type*, i64 number) { return PluginParser::of(p).number(-number - own_number); },
    .entry = [](Parser& p, Func* d, Stmt* body, usize) { PluginParser::of(p).own_numbers(d, body); },
};
template <> constexpr Plugin::MemberPointers effects<Plugin::MemberPointers> = {
    .inside = [](Parser&, Ftl::Type* t) {
        bool any = false;
        return each_member_pointer(t, 0, [&](u32) { any = true; }), any;
    },
    .nulls = [](Parser& p, Expr* obj) { return PluginParser::of(p).null_members(obj); },
    .put = [](Parser& p, Var* in, u32 offset, const Expr* e) {
        PluginParser::of(p).put_word(in, offset, e->ival ? address_of_function(e->ival) : 0);
    },
    .call = [](Parser& p, Expr* bound, Ftl::Type* t) { PluginParser::of(p).member_call(bound, t); },
    .cast = [](Parser& p, Expr* e, Ftl::Type* to, i64 delta) { return PluginParser::of(p).member_cast(e, to, delta); },
    .load = [](IR::Lowerer& l, const Ftl::Type* t, IR::Inst* addr, u8, bool) {
        return IR::PluginLowerer::load_member(l, t, addr);
    },
    .store = [](IR::Lowerer& l, const Ftl::Type* t, IR::Inst* addr, IR::Inst* v, u8, bool) {
        IR::PluginLowerer::store_member(l, t, addr, v);
    },
    .set_null = [](IR::Lowerer& l, IR::Inst* addr, const Ftl::Type* t) {
        each_member_pointer(t, 0, [&](u32 at) { IR::PluginLowerer::store_null(l, addr, at); });
    },
};
template <> constexpr Plugin::Abi effects<Plugin::Abi> = {
    .place_virtual_bases = [](Parser&, Ftl::Type* cls, u32& align, u32, u32) {
        u32 end = cls->sd->nvsize = cls->sd->dsize;
        for (VBase& v : cls->sd->vbases) {
            v.offset = v.ptr_offset = (end + v.ty->align - 1) / v.ty->align * v.ty->align;
            end = v.offset + v.ty->size, align = max(align, v.ty->align);
        }
        return end;
    },
    .virtual_base = [](Parser& p, Expr* obj, const VBase& v) { return PluginParser::of(p).part_at(obj, v.offset, v.ty); },
    .pass_tables = [](Parser& p, Ftl::Type*, Expr*) { return PluginParser::of(p).marked("passed", nullptr); },
    .enter_tables = [](Parser& p, Ftl::Type*, Expr*, Var*) { return PluginParser::of(p).marked("entered", nullptr); },
    .adjusted_this = [](Parser& p, Var* v, SrcLoc) {
        return PluginParser::of(p).marked("adjusted", PluginParser::of(p).adjusted(v));
    },
    .caught_base = [](Parser& p, Var* v, Var* code, SrcLoc) { return PluginParser::of(p).caught_part(v, code); },
    .type_id = [](Parser& p, Ftl::Type*, Ftl::Type* as, SrcLoc) {
        return PluginParser::of(p).same_bits(PluginParser::of(p).variable("info"), as);
    },
    .delete_object = [](Parser& p, Ftl::Type*, Var*, Expr* usual, SrcLoc) {
        return PluginParser::of(p).marked("deleted", usual);
    },
    .static_guard = [](Parser& p, u32, Var*, Var*, Expr* init, Expr* done, SrcLoc) {
        return PluginParser::of(p).marked("guarded", PluginParser::of(p).comma_of(init, done));
    },
};
template <> constexpr Plugin::Library effects<Plugin::Library> = {
    .unit = [](bool, bool, Vec<String>*, String& macros) { macros += "#define HOOKED 1\n"; },
    .unseen = [](const Preprocessor&, u32 name) { return interner().name(name) == "HOOKED"; },
    .header = [](const String& dir, StringView name) { return name.starts_with("hooked/") ? dir + String(name.substr(6)) : String(); },
    .text = [](const String& path) { return path.ends_with("case.cpp") ? StringView("enum { from_text = 42 };\n") : StringView(); },
    .builtin_function = [](Parser& p, StringView name, SrcLoc) {
        return name == "strlen" ? static_cast<Func*>(PluginParser::of(p).named("length", EntryKind::Func)) : nullptr;
    },
    .owns = [](const Parser& p, const Entry* e) {
        return e && e->kind == EntryKind::Func && static_cast<const Func*>(e->p)->runtime && !static_cast<const PluginParser&>(p).in_runtime();
    },
    .beside = [](Parser&, Func* f, const Entry&) { return f; },
};
template <> constexpr Plugin::Float128 effects<Plugin::Float128> = {
    .type = [](Parser& p) { return PluginParser::of(p).own_float128(); },
    // (a comparison's result comes too, and stays)
    .retyped = [](Parser& p, Expr* e, Ftl::Type* t) { return e->ty->size == t->size ? PluginParser::of(p).same_bits(e, t) : e; },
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
    if (a == "--without=classes.store") return Plugin::classes.store = {}, true;
    if (!a.starts_with("--on=")) return false;
    hook_test.on.push_back(String(a.substr(5)));
    const Pair<const char*, bool*> topics[] = {
        {"function_pointers", &Plugin::function_pointers.on}, {"shared", &Plugin::shared.on}, {"objects", &Plugin::objects.on},
        {"names", &Plugin::names.on}, {"instantiation", &Plugin::instantiation.on}, {"classes", &Plugin::classes.on},
        {"callables", &Plugin::callables.on}, {"exceptions", &Plugin::exceptions.on}, {"abi", &Plugin::abi.on},
        {"member_pointers", &Plugin::member_pointers.on}, {"library", &Plugin::library.on}, {"library_exceptions", &Plugin::library_exceptions.on},
        {"float128", &Plugin::float128.on},
        {"abi.cookie_start", &Plugin::abi.cookie_start}, {"abi.cxx11_pod", &Plugin::abi.cxx11_pod},
        {"library.new_outside", &Plugin::library.new_outside}, {"library.c_only", &Plugin::library.c_only},
        {"whole.other_malloc", &Plugin::whole.other_malloc}, {"whole.system_threads", &Plugin::whole.system_threads},
    };
    for (const auto& [name, on] : topics)
        if (a.substr(5) == name) *on = true;
    if (a == "--on=whole.image_headers") Plugin::whole.image_headers = 1;
    if (a == "--on=c_types") Plugin::c_types = {.on = true, .long_size = 4, .wchar_size = 2, .whole_bit_units = true, .int_enums = true};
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
        HOOK(number)
        HOOK(attribute)
        HOOK(attributed)
        HOOK(pointer)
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
        HOOK(thread_object)
        HOOK(plan)
        HOOK(section)
        HOOK(fill)
        HOOK(fill_pe)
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
        HOOK(unseen)
        HOOK(header)
        HOOK(text)
        HOOK(builtin_function)
        HOOK(owns)
        HOOK(beside)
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
        HOOK(bad_cast)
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
    Override naming(Plugin::exact_words.on, true);
    Override of(Plugin::exact_words.of, td);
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

Stmt* PluginParser::when_then(Expr* cond, Stmt* then) {
    Stmt* s = mk_stmt(StmtKind::If, {});
    s->expr = cond, s->body = then;
    return s;
}
// return f(...): with d's parameters from 'from' up to 'to', and its place for a class as the result.
Stmt* PluginParser::returned_call(Func* d, Func* f, usize from, usize to) {
    const bool none = f->ty->base->is_aggregate() || f->ty->base->kind == TypeKind::Void;
    Expr* c = mk(ExprKind::Call, none ? void_type : f->ty->base, {});
    c->fn = f, use(f);
    for (usize i = 0; i < to; ++i)
        if (i >= from || i < d->hidden) c->args().push_back(var_node(d->params[i], d->params[i]->ty, {}));
    return none ? block_of({expr_stmt(c, {}), return_of(nullptr, {})}, {}) : return_of(c, {});
}

// function_pointers
void PluginParser::put_word(Var* in, u32 offset, i64 word) {
    if (in->data().size() < offset + 8) in->data().resize(offset + 8);
    std::memcpy(in->data().data() + offset, &word, 8);
}
// Compares the pointer with the address of each function of its type. ('this' is right already for those of a base: member_call.)
bool PluginParser::choose_by_address(Func* d, const String& key, const UnorderedMap<Func*, Vec<Ftl::Type*>>& via_base) {
    Vec<Func*> functions = addr_taken_[key];
    for (const auto& [f, path] : via_base) functions.push_back(f);
    if (std::exchange(hook_test.chosen[d], functions.size() + 1) == functions.size() + 1) return false;
    Override in(fn_, d);
    d->locals.resize(d->params.size());
    const bool last = d->fp_id > d->hidden;
    d->body = block_of({}, {});
    for (Func* f : functions) {
        Expr* address = int_lit(address_of_function(func_ids_[f]), long_type);
        Expr* same = op(ExprKind::Eq, cast(var_ref(d->params[d->fp_id], {}), long_type), address);
        d->body->list().push_back(when_then(same, returned_call(d, f, d->hidden + !last, last ? d->fp_id : d->params.size())));
    }
    return true;
}
// The argument at ap. Then ap leaves one out, which FTLC wouldn't.
Expr* PluginParser::every_second(Expr* ap, i64 step) {
    Var* at = new_temp(long_type, {});
    Expr* moved = assign(ap, cast(op(ExprKind::Add, var_ref(at, {}), int_lit(2 * step, long_type)), ap->ty));
    return comma(comma(assign(var_ref(at, {}), cast(ap, long_type)), moved), cast(var_ref(at, {}), ptr(void_type)));
}

// exceptions: one is in the program's array 'room', behind 16 bytes for FTLC's count.
Expr* PluginParser::own_memory(Var* p) {
    auto* room = static_cast<Var*>(named("room", EntryKind::Var));
    return room ? assign(var_ref(p, {}), cast(op(ExprKind::Add, address_of(room), int_lit(16, long_type)), p->ty)) : nullptr;
}
// The type that __cxa_current_exception_type gives: always long. And the text about an exception that nobody catches: none.
void PluginParser::other_current() {
    const Entry* text = hook_entry(HookId::lib_exc_current);
    if (Func* f = text && text->kind == EntryKind::Func ? static_cast<Func*>(text->p) : nullptr; f && !f->body)
        f->body = return_of(int_lit(0, f->ty->base), {});
    const Entry* e = std_entry(interner().intern("__ftl_exc_type_info"));
    Func* f = e && e->kind == EntryKind::Func ? static_cast<Func*>(e->p) : nullptr;
    if (!f || !f->referenced || f->body) return;
    Override in(fn_, f);
    f->body = return_of(cast(addr_of(typeid_object(long_type, {})), f->ty->base), {});
}
// A handler takes only the very type, by its own number; nothing is freed, but the program's 'freed' is called.
void PluginParser::own_matching() {
    Override no_check(no_exc_check_, true);
    {
        Override in(fn_, exc_isa_);
        Expr* caught = op(ExprKind::Add, cast(var_ref(exc_isa_->params[1], {}), long_type), int_lit(own_number, long_type));
        Expr* same = op(ExprKind::Eq, cast(var_ref(exc_isa_->params[0], {}), long_type), caught);
        exc_isa_->body = return_of(cast(same, long_type), {});
    }
    Override in(fn_, exc_free_);
    exc_free_->body = named("freed", EntryKind::Func) ? expr_stmt(own_call("freed", {}), {}) : block_of({}, {});
}

// classes: each word that says an object's class has a table, which begins with the word's place in the object.
Var* PluginParser::table_of(Ftl::Type* cls, u32 word) {
    for (const auto& t : hook_test.tables)
        if (t.cls->sd == cls->sd && t.word == word) return t.var;
    Var* v = new_global("table<" + type_key(cls) + ">+" + std::to_string(word), long_type);
    v->has_init = v->referenced = true;
    put_word(v, 0, word);
    return hook_test.tables.push_back({cls, word, v}), v;
}
Expr* PluginParser::store_tables(Ftl::Type* cls, Expr* obj) {
    Expr* all = nullptr;
    auto store = [&](Expr* part, u32 at, u32 word) {
        Expr* one = assign(member(part, word, long_type), address_of(table_of(cls, at + word)));
        all = all ? comma(all, one) : one;
    };
    Vec<u32> words;
    collect_cid_offsets(cls, 0, words);
    if (!contains(words, cls->sd->cid_offset)) words.push_back(cls->sd->cid_offset);
    for (u32 w : words) store(obj, 0, w);
    for (const VBase& v : cls->sd->vbases)
        if (v.ty->sd->polymorphic) store(vbase_lvalue(obj, v), v.offset, v.ty->sd->cid_offset);
    return all;
}
Expr* PluginParser::place_from(Ftl::Type* from, Var* p) {
    return word_at(word_at(op(ExprKind::Add, cast(var_ref(p, {}), long_type), int_lit(from->sd->cid_offset, long_type))));
}
// A virtual call compares the object's word with each table, and calls the function of that class.
void PluginParser::choose_by_table() {
    for (usize i = 0; i < dispatch_order_.size(); ++i) {
        Func *f = dispatch_order_[i], *d = dispatchers_[f];
        if (std::exchange(hook_test.chosen[d], hook_test.tables.size() + 1) == hook_test.tables.size() + 1) continue;
        Stmt* choice = block_of({}, {});
        for (Ftl::Type* c : poly_family(f->cls)) {
            u32 at = 0, to = 0;
            if (c->sd != f->cls->sd) is_base_of(f->cls, c, &at);
            const u32 word = at + f->cls->sd->cid_offset;
            if (none_of(hook_test.tables, [&](const auto& t) { return t.cls->sd == c->sd && t.word == word; })) continue;
            Func* impl = final_overrider(c, f);
            if (impl->is_pure) continue;
            if (c->sd != impl->cls->sd) is_base_of(impl->cls, c, &to);
            const Plugin::Overrider one{c, impl, at, to};
            Override overrider(Plugin::classes.overrider, &one);
            build_dispatcher(f, d);
            Override in(fn_, d);
            Expr* self = cast(var_ref(d->params[f->hidden - 1], {}), long_type);
            Expr* table = word_at(op(ExprKind::Add, self, int_lit(f->cls->sd->cid_offset, long_type)));
            choice->list().push_back(when_then(op(ExprKind::Eq, table, address_of(table_of(c, word))), d->body));
        }
        d->body = choice;
    }
}

// member_pointers: see IR::PluginLowerer
Expr* PluginParser::null_members(Expr* obj) {
    Expr* all = nullptr;
    each_member_pointer(obj->ty, 0, [&](u32 at) {
        Expr* one = assign(member(obj, at, long_type), int_lit(-1, long_type));
        all = all ? comma(all, one) : one;
    });
    return all;
}
void PluginParser::member_call(Expr* bound, Ftl::Type* t) {
    Var* pointer = new_temp(long_type, {});
    Expr* set = assign(var_ref(pointer, {}), cast(bound->b, long_type));
    Expr* self = op(ExprKind::Add, cast(bound->a, long_type), part_of(var_ref(pointer, {}), ExprKind::Shr, 32));
    bound->a = cast(self, bound->a->ty);
    Expr* address = part_of(var_ref(pointer, {}), ExprKind::BitAnd, 0xffffffff);
    bound->b = un(ExprKind::Cast, t, comma(set, address));  // (this comes first)
}
Expr* PluginParser::member_cast(Expr* e, Ftl::Type* to, i64 delta) {
    // (so that calls find the function)
    mfp_bases_[sig_key(to->base)].push_back({sig_key(e->ty->base), to->mem_of, e->ty->mem_of});
    Var* pointer = new_temp(long_type, {});
    Expr* set = assign(var_ref(pointer, {}), un(ExprKind::Cast, long_type, e));
    Expr* moved = part_of(var_ref(pointer, {}), ExprKind::Add, delta * (i64(1) << 32));
    return un(ExprKind::Cast, to, comma(set, cond_of({long_type, var_ref(pointer, {}), moved, int_lit(0, long_type)}, {})));
}

// abi and library_exceptions: the program's variable of that name
Expr* PluginParser::variable(StringView name) {
    auto* v = static_cast<Var*>(named(name, EntryKind::Var));
    return v ? var_ref(v, {}) : nullptr;
}
// e, and first the program's variable 'name' counts.
Expr* PluginParser::marked(StringView name, Expr* e) {
    if (!variable(name)) return e;
    Expr* count = assign(variable(name), bin(ExprKind::Add, int_type, variable(name), number(1)));
    return e ? comma(count, e) : count;
}
// place_virtual_bases gives a virtual base a fixed place, which FTLC has in the lower half of -1 - code.
Expr* PluginParser::caught_part(Var* p, Var* code) {
    Expr* place = part_of(op(ExprKind::Sub, int_lit(-1, long_type), var_ref(code, {})), ExprKind::BitAnd, 0xffffffff);
    return op(ExprKind::Add, var_ref(p, {}), place);
}
Expr* PluginParser::adjusted(Var* p) {
    const Plugin::Overrider& o = *Plugin::classes.overrider;
    return part_of(cast(var_node(p, p->ty, {}), long_type), ExprKind::Add, i64(o.to) - i64(o.at));
}

// callables: back from the plugin's number to FTLC's.
void PluginParser::own_numbers(Func* d, Stmt* body) {
    Override in(fn_, d);
    Var* id = d->params[d->hidden];
    Stmt* back = expr_stmt(assign(var_ref(id, {}), op(ExprKind::Add, var_ref(id, {}), int_lit(own_number, long_type))), {});
    body->list().insert(body->list().begin(), when_then(var_ref(id, {}), back));
}

}
}

FTLC_PLUGIN({.name = "hooks", .hooks = &Ftl::test_hooks})
