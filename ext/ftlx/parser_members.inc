// ftlc-ext: members of Parser (included inside the class). Defined in ftlx/fnptr/real_fnptr.cpp.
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
    UnorderedMap<const StructDef*, signed char> ftlx_plain_copies_;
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
    UnorderedMap<Func*, Func*> ftlx_rests_;
    Vec<Func*> ftlx_likely(Type* fty, const String& key);
    void ftlx_dispatcher(Func* d, Type* fty, const UnorderedMap<Func*, Vec<Type*>>& via_base, const Vec<Func*>& likely);
    Vec<Type*> ftlx_types_;
    UnorderedMap<String, Func*> ftlx_fns_;
    Vec<Func*> ftlx_naked_;  // (those that may throw if the program has exceptions)
    Vec<FtlxVariadic> ftlx_variadics_;
    usize ftlx_variadics_built_ = 0;
    Expr* ftlx_va_next(Expr* ap, Type* t, i64 step, SrcLoc loc);
    bool ftlx_formats();
    bool ftlx_cursors_ = false;
    UnorderedSet<const Func*> ftlx_plain_;
    UnorderedSet<Var*> ftlx_rt_vars_, ftlx_user_vars_;
    bool ftlx_quiet_ = false;  // calls that are being made don't throw
    Func* ftlx_rt(StringView name);
    // Functions by number: ftlx/fnptr/fn_number.h.
    usize ftlx_id(Func* f);
    Type* ftlx_id_type(Func* f);
    Expr* ftlx_fn_word(Func* f);
    void ftlx_note_global(Var* g, bool is_inline);
    void ftlx_note_extern(Var* g, u32 ns);
    Func* ftlx_runtime(StringView name);
    UnorderedSet<const Var*> ftlx_weak_vars_;
    UnorderedMap<const Var*, u32> ftlx_var_ns_;  // upstream's name of a variable leaves its namespace out
    Vec<Var*> ftlx_fn_vars_;
    Var* ftlx_fn_var(i64 id);
    void ftlx_put_fn(Var* g, u32 off, i64 id);
#ifdef FTLC_EXT_CXX
#include "ftlx/cxx/members.inc"
#else
#include "ftlx/cxx/none.inc"
#endif
#ifdef FTLC_EXT_GNU
#include "ftlx/gnu/members.inc"
#else
#include "ftlx/gnu/none.inc"
#endif
#ifdef FTLC_EXT_LIBSTDCXX
#include "ftlx/stdcxx/members.inc"
#else
#include "ftlx/stdcxx/none.inc"
#endif
#ifdef FTLC_EXT_DYNAMIC
#include "ftlx/dyn/members.inc"
#else
#include "ftlx/dyn/none.inc"
#endif
#ifdef FTLC_EXT_LIBC
#include "ftlx/libc/members.inc"
#else
#include "ftlx/libc/none.inc"
#endif
#ifdef FTLC_EXT_OBJECTS
    void ftlx_unit_inline();  // ftlx/objects/unit.cpp
#endif
