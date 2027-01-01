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
    Func* ftlx_runtime(StringView name);
    Var* ftlx_fn_var(i64 id);
    void ftlx_put_fn(Var* g, u32 off, i64 id);
    // What the parts above do: here as if there were none of it.
    static bool ftlx_gnu_member_slot(i64, i64&) { return false; }
    static bool ftlx_leaves(const Func*) { return false; }
    static bool ftlx_gnu_frame_table() { return false; }
    static Func* ftlx_gnu_entry(Func* f, usize) { return f; }
    static Func* ftlx_gnu_entry_common() { return nullptr; }
    static bool ftlx_assigned() { return false; }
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
        UnorderedMap<const Func*, Pair<usize, usize>> built_;  // of a dispatcher: how many functions and base classes it was made for, + 1
    };
    State& ext() const { return prog_.plugin.as<State>(); }
};

}

inline Ftlx::ProgramExt& ext(const Program& p) { return p.plugin.as<PluginParser::State>(); }
}
