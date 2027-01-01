// The parser as the plugin sees it: FTLC's own, with functions of the plugin's. It has no data of its own (a Parser is never made as one);
// what it keeps is in State, on the Program.
#pragma once
#include "interop/interop.h"

namespace Ftl {
namespace {

struct PluginParser : Parser {
    static PluginParser& of(Parser& p) { return static_cast<PluginParser&>(p); }
    enum class FtlxKind : u8 { None, Int, Float, Regs, Memory };
    struct FtlxPlace {
        FtlxKind kind = FtlxKind::None;
        bool on_stack = false;
        u8 x87 = 0;  // how many values
        u8 cls[2] = {0, 0};
        u8 reg[2] = {0, 0};
        u32 at = 0;
        Type* t = nullptr;
    };
    struct FtlxLayout {
        Vec<FtlxPlace> args;
        FtlxPlace ret;
        usize stack_words = 0;
        usize sse_used = 0, gp_used = 0;
    };
    struct FtlxVariadic {
        Func* fn;
        Type* sig;
    };
    bool ftlx_plain_copy(Type* t);
    bool ftlx_by_value(const Type* p);
    bool ftlx_marshalled(const Type* fty, usize from);
    FtlxPlace ftlx_classify(Type* t);
    FtlxLayout ftlx_layout(const Vec<Type*>& args, Type* ret);
    usize ftlx_assemble(StringView text);
    Func* ftlx_naked(StringView name, Type* ret, ListRef<Type*> ps, StringView text, bool nothrow = false);
    Func* ftlx_icall();
    Func* ftlx_entry_common();
    Func* ftlx_jump(const String& shape);
    Expr* ftlx_word(Var* a, usize k, Type* t);
    Expr* ftlx_copy(Expr* to, Expr* from, Type* t);
    void ftlx_marshal_call(Func* d, Type* fty, usize first, usize end, Expr* target = nullptr);
    void ftlx_direct_call(Func* d, Type* fty, usize first, usize end, Expr* target = nullptr);
    Func* ftlx_entry(Func* f);
    Expr* ftlx_call_variadic(Expr* fp, Type* fty, Vec<Expr*>& args, SrcLoc loc);
    bool ftlx_prepare();
    Vec<Func*> ftlx_likely(Type* fty, const String& key);
    bool ftlx_dispatch(Func* d, Type* fty, const String& key, bool open, const UnorderedMap<Func*, Vec<Type*>>& via_base);
    void ftlx_dispatcher(Func* d, Type* fty, const UnorderedMap<Func*, Vec<Type*>>& via_base, const Vec<Func*>& likely);
    Expr* ftlx_va_next(Expr* ap, Type* t, i64 step, SrcLoc loc);
    bool ftlx_formats();
    Func* ftlx_rt(StringView name);
    usize ftlx_id(Func* f);
    Type* ftlx_id_type(Func* f);
    Expr* ftlx_fn_word(Func* f);
    void ftlx_note_global(Var* g);
    void ftlx_note_extern(Var* g, u32 ns);
    Func* ftlx_runtime(StringView name);
    Var* ftlx_fn_var(i64 id);
    void ftlx_put_fn(Var* g, u32 off, i64 id);
    bool ftlx_c_named(const Func* f) const;
    bool ftlx_own_version(const Func* f) const;
    void ftlx_unit_name(const String& name, bool weak, bool hidden);
    void ftlx_import(Func* f, String symbol);
    void ftlx_import_address(Func* f, String symbol);
    bool ftlx_import_runtime();
    void ftlx_dynamic_start();
    bool ftlx_statics();
    bool ftlx_dynamic();
    UnorderedSet<const Func*> ftlx_stateful(UnorderedSet<const Func*>* direct = nullptr) const;
    Expr* ftlx_call_outside(Func* f, Vec<Expr*>& args, SrcLoc loc);
    bool ftlx_outside(const Func* f);
    Type* ftlx_outside_type(Func* f);
    bool ftlx_offers(StringView n);
    bool ftlx_not_c_library(const Func* f, StringView n);
    bool ftlx_replace_runtime();
    static void ftlx_visibility(const LexResult& lx, usize from);
    static bool ftlx_replaced(StringView n);
    // The system's C library: system.cpp. Its printf and the like: stdio.cpp. --own: own.cpp.
    bool ftlx_system_variadic(const Func* f);  // a call of it needs the arguments' types
    void ftlx_forward(Func* f, Func* to);
    bool ftlx_system_entry();
    bool ftlx_system();
    void ftlx_main_tls();
    bool ftlx_thread_exit();
    bool ftlx_no_libc();
    bool ftlx_no_main();
    Expr* ftlx_system_stdio(StringView name, Vec<Expr*>& args, SrcLoc loc);
    static void ftlx_find_assigned();
    bool ftlx_assigned();
    Expr* ftlx_assigned_stdio(StringView name, Vec<Expr*>& args, SrcLoc loc);
    Expr* ftlx_assigned_print(StringView name, SrcLoc loc);
    bool ftlx_stdio(StringView name, Vec<Expr*>& args, SrcLoc loc, Expr*& made);
    const Var* ftlx_state_of(const Func* f);
    void ftlx_own_check();
    void ftlx_own_memory();
    bool ftlx_owned(Func* f, const String& n);
    // Complex numbers: complex.cpp.
    Func* ftlx_complex_function(StringView name, SrcLoc loc);
    const char* ftlx_cplx_name(Type* part);
    Type* ftlx_cplx_plain(Type* t);
    Type* ftlx_runtime_tag(StringView name);
    Func* ftlx_complex_long(const Func* f, SrcLoc loc);
    Expr* ftlx_complex_builtin(StringView name, SrcLoc loc);
    Expr* ftlx_complex_make(Type* t, Expr* re, Expr* im, SrcLoc loc);
    Expr* ftlx_to_complex(Expr* e, Type* t);
    StringView ftlx_complex_runtime(StringView name, const Vec<Expr*>& args);
    // What the parts for C++ do: here as if there were none of it.
    static String ftlx_cxx_name(const Func*) { return {}; }
    static bool ftlx_everywhere(const Func*) { return false; }
    static bool ftlx_for_others(const Func*) { return false; }
    static bool ftlx_cxx_variables() { return false; }
    static void ftlx_touch_import(const String&) {}
    static void ftlx_touch_export(const String&) {}
    static Func* ftlx_std_init() { return nullptr; }
    static bool ftlx_may_raise(const Func*) { return true; }
    static String ftlx_gnu_twin(const Func*) { return {}; }
    static void ftlx_other_form(const Func*) {}
    static bool ftlx_split(const Func*) { return false; }
    static Func* ftlx_gnu_part(Func* f) { return f; }
    static void ftlx_gnu_import_split(const Func*) {}
    static bool ftlx_gnu_classes() { return false; }
    static bool ftlx_gnu_member_slot(i64, i64&) { return false; }
    static bool ftlx_leaves(const Func*) { return false; }
    static bool ftlx_gnu_frame_table() { return false; }
    static Func* ftlx_gnu_entry(Func* f, usize) { return f; }
    static Func* ftlx_gnu_entry_common() { return nullptr; }
    struct State : Ftlx::ProgramExt {
        UnorderedMap<const StructDef*, signed char> plain_copies_;
        UnorderedMap<Func*, Func*> rests_;
        UnorderedMap<String, Func*> fns_;
        Vec<Type*> types_;
        Vec<Func*> naked_;  // (those that may throw if the program has exceptions)
        Vec<FtlxVariadic> variadics_;
        usize variadics_built_ = 0;
        bool cursors_ = false, quiet_ = false;  // quiet_: calls that are being made don't throw
        Vec<Var*> fn_vars_;
        UnorderedSet<const Func*> plain_;
        UnorderedSet<Var*> rt_vars_, user_vars_;
        UnorderedSet<const Var*> weak_vars_;
        Func* pop_ = nullptr;
        Vec<Func*> kept_;
        bool dynamic_started_ = false, thread_tls_ = false, no_libc_started_ = false;
        Func *main_ = nullptr, *begin_ = nullptr;
        UnorderedSet<const Func*> settled_;
        UnorderedSet<String> math_;
        UnorderedMap<u32, Func*> complex_functions_;
        UnorderedSet<const void*> exported_;
        UnorderedSet<String> wanted_, offered_;
        UnorderedMap<const Func*, Pair<usize, usize>> built_;  // of a dispatcher: how many functions and base classes it was made for, + 1
    };
    State& ext() const { return prog_.plugin.as<State>(); }
};

}

inline Ftlx::ProgramExt& ext(const Program& p) { return p.plugin.as<PluginParser::State>(); }
}
