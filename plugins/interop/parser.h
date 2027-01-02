// The parser as the plugin sees it: FTLC's own, with functions of the plugin's. It has no data of its own (a Parser is
// never made as one); what it keeps is in State, on the Program.
#pragma once
#include "interop/interop.h"

namespace Ftl {
namespace {

struct PluginParser : Parser {
    static PluginParser& of(Parser& p) { return static_cast<PluginParser&>(p); }
    enum class PassKind : u8 { None, Int, Float, Regs, Memory };
    struct ArgPlace {
        PassKind kind = PassKind::None;
        bool on_stack = false;
        u8 x87 = 0;  // how many values
        u8 cls[2] = {0, 0};
        u8 reg[2] = {0, 0};
        u32 at = 0;
        Type* t = nullptr;
    };
    struct CallLayout {
        Vec<ArgPlace> args;
        ArgPlace ret;
        usize stack_words = 0;
        usize sse_used = 0, gp_used = 0;
    };
    struct VariadicCall {
        Func* fn;
        Type* sig;
    };
    bool plain_copy(Type* t);
    bool passed_by_value(const Type* p);
    bool needs_marshalling(const Type* fty, usize from);
    ArgPlace classify_arg(Type* t);
    CallLayout call_layout(const Vec<Type*>& args, Type* ret);
    usize assemble_text(StringView text);
    Func* naked(StringView name, Type* ret, ListRef<Type*> ps, StringView text, bool nothrow = false);
    Func* indirect_call();
    Func* entry_common();
    Func* jump_to_address(const String& shape);
    Expr* word_of(Var* a, usize k, Type* t);
    Expr* copy_value(Expr* to, Expr* from, Type* t);
    void marshal_call(Func* d, Type* fty, usize first, usize end, Expr* target = nullptr);
    void direct_call(Func* d, Type* fty, usize first, usize end, Expr* target = nullptr);
    Func* entry_stub(Func* f);
    Expr* call_variadic_address(Expr* fp, Type* fty, Vec<Expr*>& args, SrcLoc loc);
    bool prepare_module();
    Vec<Func*> likely_targets(Type* fty, const String& key);
    bool fill_dispatcher(
        Func* d, Type* fty, const String& key, bool open, const UnorderedMap<Func*, Vec<Type*>>& via_base);
    void write_dispatcher(
        Func* d, Type* fty, const UnorderedMap<Func*, Vec<Type*>>& via_base, const Vec<Func*>& likely);
    Expr* va_next(Expr* ap, Type* t, i64 step, SrcLoc loc);
    bool formats();
    Func* rt_func(StringView name);
    usize fn_id(Func* f);
    Type* id_type(Func* f);
    Expr* fn_word(Func* f);
    void note_global(Var* g);
    void note_extern(Var* g, u32 ns);
    Func* find_runtime(StringView name);
    Var* fn_var(i64 id);
    void put_fn(Var* g, u32 off, i64 id);
    bool c_named(const Func* f) const;
    bool own_version(const Func* f) const;
    void unit_name(const String& name, bool weak, bool hidden);
    void import_function(Func* f, String symbol);
    void import_address(Func* f, String symbol);
    bool import_runtime();
    void dynamic_start();
    bool order_statics();
    bool dynamic();
    UnorderedSet<const Func*> stateful_functions(UnorderedSet<const Func*>* direct = nullptr) const;
    Expr* call_returning_twice(Func* f, Vec<Expr*>& args, SrcLoc loc);
    Expr* call_outside(Func* f, Vec<Expr*>& args, SrcLoc loc);
    bool defined_outside(const Func* f);
    Type* outside_type(Func* f);
    bool offers(StringView n);
    bool not_c_library(const Func* f, StringView n);
    static bool builtin_in_c(StringView n);
    static bool has_wrapper(StringView n);
    int system_declares(const Entry* e) const;
    Func* beside_builtin(Func* f, const Entry& was);
    String symbol_of(const Func* f) const;
    bool replace_runtime();
    static void visibility(const LexResult& lx, usize from);
    static bool is_replaced(StringView n);
    // The system's C library: calls/system.cpp. Its printf and the like: calls/stdio.cpp. --own: calls/own.cpp.
    bool system_variadic(const Func* f);  // a call of it needs the arguments' types
    void forward_to(Func* f, Func* to);
    bool system_entry();
    bool use_system();
    Expr* thread_object(SrcLoc loc);
    void main_tls();
    bool thread_exit();
    bool no_libc();
    bool no_main();
    Expr* system_stdio(StringView name, Vec<Expr*>& args, SrcLoc loc);
    static void find_assigned();
    bool prepare_assigned();
    Expr* assigned_stdio(StringView name, Vec<Expr*>& args, SrcLoc loc);
    Expr* assigned_print(StringView name, SrcLoc loc);
    bool stdio_call(StringView name, Vec<Expr*>& args, SrcLoc loc, Expr*& made);
    const Var* state_of(const Func* f);
    void own_check();
    void use_own_memory();
    bool stays_own(Func* f, const String& n);
    // Complex numbers: complex_types/complex.cpp.
    Func* complex_function(StringView name, SrcLoc loc);
    const char* cplx_name(Type* part);
    Type* cplx_plain(Type* t);
    Type* runtime_tag(StringView name);
    Func* complex_long(const Func* f, SrcLoc loc);
    Expr* long_complex_builtin(StringView name, SrcLoc loc);
    Expr* complex_make(Type* t, Expr* re, Expr* im, SrcLoc loc);
    Expr* to_complex(Expr* e, Type* t);
    StringView complex_runtime(StringView name, const Vec<Expr*>& args);
    // What the parts for C++ do: here as if there were none of it.
    static String cxx_name(const Func*) { return {}; }
    static bool everywhere(const Func*) { return false; }
    static bool for_others(const Func*) { return false; }
    static bool cxx_variables() { return false; }
    static void touch_import(const String&) {}
    static void touch_export(const String&) {}
    static Func* init_std() { return nullptr; }
    static bool can_raise(const Func*) { return true; }
    static String gnu_twin(const Func*) { return {}; }
    static void other_form(const Func*) {}
    static bool is_split(const Func*) { return false; }
    static Func* gnu_part(Func* f) { return f; }
    static void gnu_import_split(const Func*) {}
    static bool gnu_classes() { return false; }
    static bool gnu_member_slot(i64, i64&) { return false; }
    static bool lets_exceptions_out(const Func*) { return false; }
    static bool gnu_frame_table() { return false; }
    static Func* gnu_entry(Func* f, usize) { return f; }
    static Func* gnu_entry_common() { return nullptr; }
    struct State : Ftlx::ProgramExt {
        UnorderedMap<const StructDef*, signed char> plain_copies_;
        UnorderedMap<Func*, Func*> rests_;
        UnorderedMap<String, Func*> fns_;
        Vec<Type*> types_;
        Vec<Func*> naked_;  // (those that may throw if the program has exceptions)
        Vec<VariadicCall> variadics_;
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
        UnorderedMap<u32, Func*> complex_functions_;
        UnorderedSet<const void*> exported_;
        UnorderedSet<String> wanted_, offered_;
        UnorderedMap<const Func*, Pair<usize, usize>>
            built_;  // of a dispatcher: how many functions and base classes it was made for, + 1
        UnorderedSet<const Func*> wrapped_;  // the declarations of what rt/system.c wraps
    };
    State& ext() const { return prog_.plugin.as<State>(); }
};

}

inline Ftlx::ProgramExt& ext(const Program& p) { return p.plugin.as<PluginParser::State>(); }
}
