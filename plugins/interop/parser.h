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
    void note_global(Var* g, bool is_inline);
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
    static void visibility(const LexResult& lx, usize from, bool cxx);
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
    static String gnu_symbol(const void*) { return {}; }
    static bool gnu_shares() { return false; }
    static String gnu_local(const Func*, u32, const Var*) { return {}; }
    static bool gnu_moves(const Func*, const Func*) { return false; }
    static Expr* gnu_store(Type*, Expr* obj) { return obj; }
    static Var* gnu_type_info(Type*) { return nullptr; }
    static bool gnu_fill_next() { return false; }
    static Expr* gnu_cast(Type*, Type*, Var*) { return nullptr; }
    static i64 gnu_slot(const Func*) { return 0; }
    static void gnu_image(Var*) {}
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
    // C++ across files: classes/tables.cpp.
    // The last three: -fabi=gnu, a class with virtual bases.
    struct ClassTable { Type* c; u32 word; Var* g; i32 node = -1; Type* whole = nullptr; u32 base = 0; };
    // Vcall: also what the class table has that many bytes before the first slot.
    struct SlotTarget : Plugin::Overrider { i64 delta = 0, vcall = 0; };
    struct ThrownType { Type* t; Var* g; };
    struct CallableRecord { Var* g; Func *manage, *call; i64 number; };
    String cxx_name(Func* f, bool library = false);
    Var* type_record(Type* t);
    // Templates: instantiation/templates.cpp.
    bool everywhere(const Func* f) const;
    // members and friends that are inline only by their declaration in the class: FTLC forgets it, and its optimizer
    // decides by that
    void note_inline(const Func* f, bool is_inline) {
        if (is_inline && f && Ftlx::class_tables && !in_runtime()) ext().inline_.insert(f);
    }
    void note_special(Func* f, bool is_inline);
    void note_special(Func* f, usize from);
    bool note_special(Type* cls, Var* v, usize from);
    void define_special(TemplateDef* m, const Vec<TArg>& args);
    Func* instantiated(Func* f);
    bool instantiates(Func* m);
    bool for_others(const Func* f) const;
    bool instantiate_member(usize at);
    void instantiate(Type* cls, u32 name, Type* fty);
    bool instantiate(TemplateDef* m, const Vec<TArg>& args);
    void instantiate(u32 name);
    // Names: names/names.cpp.
    struct EnumPlace { StructDef* owner; Func* fn; u32 name, nth; };
    void note_enum(const Type* t, StructDef* owner, u32 name);
    void note_typedef(const Type* t, u32 name);
    void note_inst(const Func* f, const Vec<TArg>& args);
    void note_member(const Var* v, StructDef* sd, u32 name);
    void note_instance(const Func* f, const Var* v, TemplateDef* td, const Vec<TArg>& args);
    void note_var_inst(const Var* v, TemplateDef* td, const Vec<TArg>& args);
    bool put_ns(u32 ns, String& r);
    bool put_local(Func* f, u32 name, u32 nth, String& r);
    bool put_class(StructDef* sd, String& r);
    bool put_enum_name(const Type* t, const EnumDef& d, String& r);
    bool put_template(TemplateDef* td, String& r);
    bool put_arg(const TArg& a, String& r);
    template <class Args> bool put_args(const Args& args, String& r);
    bool put_type(Type* t, String& r);
    bool put_func(Func* f, String& r);
    bool put_var(Var* v, String& r);
    String linking_key(const Func* f);  // names/names.cpp
    String linking_key(const Var* v);
    bool is_exported(const String& name) const;
    bool share_variable(Var* v, const String& name);
    bool cxx_variables();
    void touch_import(const String& name);
    void touch_export(const String& name);
    void once_list(Vec<Stmt*>& from, bool tls);
    Func* init_std();
    void init_once();
    Var* class_table(Type* c, u32 word);
    Pair<Var*, i64> word_table(Type* c, u32 word);
    Expr* store_words(Type* c, Expr* obj);
    Expr* entry_of(Expr* table, i64 k);
    struct TableWord {  // a number, or a function's address
        i64 v = 0;
        Func* f = nullptr;
        Var* g = nullptr;
        TableWord(Var* x) : g(x) {}
        TableWord(i64 n) : v(n) {}
        TableWord(int n) : v(n) {}
        TableWord(Func* g) : f(g) {}
    };
    Expr* whole_object(Type* from, Var* p, SrcLoc loc);
    Func* slot_target(const ClassTable& t, Func* f, SlotTarget* out = nullptr);
    void data_words(Var* g, const Vec<TableWord>& w);
    void put_typeid(Var* g, u32 at, Type* t);
    Func* own_delete(Type* c, bool destroying);
    void fill_table(ClassTable t);
    Expr* alloc_exception(Var* p, Type* t, SrcLoc loc);
    int exception_number(int id);
    void fill_thrown(ThrownType x);
    static bool can_raise(const Func* f);
    void exc_finish();
    void exc_aside();
    void exc_outside();
    void exc_current();
    Expr* callable(Type* cls, Type* fty, i64 number);
    void callable_entry(Func* d, Stmt* body, usize entry);
    void call_address(Func* h, Type* fty, usize n, Expr* target);
    void finish_tables();
    bool image_classes(Var* g, bool write);
    bool has_words(Type* t);
    void finish_classes();
    String linking_name(Func* f, bool library = false);
    bool put_dep(Type* t, String& r);
    Expr* call_with_args(Func* to, const Vec<Expr*>& args);
    Func* adjuster(const String& name, Func* f, const SlotTarget& one);
    static Vec<TableWord> gnu_words_virtual(const ClassTable&) { return {}; }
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
        UnorderedMap<const Var*, u32> var_ns_;  // FTLC's name of a variable leaves its namespace out
        bool dynamic_started_ = false, thread_tls_ = false, no_libc_started_ = false;
        Func *main_ = nullptr, *begin_ = nullptr;
        UnorderedSet<const Func*> settled_;
        UnorderedMap<u32, Func*> complex_functions_;
        UnorderedSet<const void*> exported_;
        UnorderedSet<String> wanted_, offered_;
        UnorderedMap<const Func*, Pair<usize, usize>>
            built_;  // of a dispatcher: how many functions and base classes it was made for, + 1
        Vec<ClassTable> tables_;
        Vec<ThrownType> thrown_;
        Vec<CallableRecord> new_callables_;
        UnorderedMap<String, Var*> callables_;
        usize filled_ = 0, thrown_filled_ = 0, callables_filled_ = 0, scanned_ = 0, seen_globals_ = 0;
            bool marking_ = false;
        Var* caught_ = nullptr;
        Func* release_ = nullptr;
        UnorderedMap<StructDef*, bool> words_;
        UnorderedMap<u32, Var*> by_name_;
        UnorderedSet<const Var*> settled_vars_, inline_vars_, std_vars_, once_;
        UnorderedSet<const Var*> late_members_;  // static members with their value outside the class, constants
                                                 // declared extern: other files may not know it
        UnorderedMap<String, Var*> type_vars_;
        UnorderedMap<Var*, Type*> typeids_;
        UnorderedMap<const Func*, bool> specials_;  // explicit specializations: inline?
        UnorderedSet<const Func*> inline_;
        UnorderedSet<const Func*> instances_;  // explicitly instantiated here: for the other files
        bool instantiates_ = false;  // functions inside such a class were made
        UnorderedMap<const Type*, EnumPlace> enums_;
        UnorderedMap<const Func*, Vec<TArg>> inst_args_;
        UnorderedMap<const Var*, Pair<StructDef*, u32>> members_;
        UnorderedMap<const Var*, Pair<TemplateDef*, Vec<TArg>>> var_insts_;
        Pair<TemplateDef*, Vec<TArg>> constant_of_{};  // the instance vtmpl_const_expr_ is the value of
        bool of_each_ = false;  // a key just made is of something each read of a header has its own of
        UnorderedMap<const Func*, Type*> thunk_of_;  // the function a closure is as a pointer
        Func* touch_ = nullptr;
        Vec<Stmt*> touches_;
        Var* std_only_ = nullptr;
        Func* std_init_ = nullptr;
        Func* aside_ = nullptr;
        UnorderedSet<const Func*> wrapped_;  // the declarations of what rt/system.c wraps
    };
    State& ext() const { return prog_.plugin.as<State>(); }
};

}

inline Ftlx::ProgramExt& ext(const Program& p) { return p.plugin.as<PluginParser::State>(); }
}
