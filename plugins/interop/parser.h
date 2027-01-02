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
    Func* find_runtime(StringView name);
    Var* fn_var(i64 id);
    void put_fn(Var* g, u32 off, i64 id);
    // What the parts above do: here as if there were none of it.
    static bool gnu_member_slot(i64, i64&) { return false; }
    static bool lets_exceptions_out(const Func*) { return false; }
    static bool gnu_frame_table() { return false; }
    static Func* gnu_entry(Func* f, usize) { return f; }
    static Func* gnu_entry_common() { return nullptr; }
    static bool prepare_assigned() { return false; }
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
        UnorderedMap<const Func*, Pair<usize, usize>>
            built_;  // of a dispatcher: how many functions and base classes it was made for, + 1
    };
    State& ext() const { return prog_.plugin.as<State>(); }
};

}

inline Ftlx::ProgramExt& ext(const Program& p) { return p.plugin.as<PluginParser::State>(); }
}
