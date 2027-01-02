// The parser as the plugin sees it: FTLC's own, with functions of the plugin's. It has no data of its own (a Parser is
// never made as one); what it keeps is in State, on the Program.
#pragma once
#include "interop/interop.h"

namespace Ftl {
namespace {

struct PluginParser : Parser {
    static PluginParser& of(Parser& p) { return static_cast<PluginParser&>(p); }
    enum class PassKind : u8 { None, Int, Float, Regs, Memory };
    struct Piece {  // a part of a value in registers
        u8 reg;     // its word in the register block
        u8 at;      // its bytes in the value
        Type* as;
    };
    struct ArgPlace {
        PassKind kind = PassKind::None;
        bool on_stack = false;
        u8 x87 = 0;  // how many values
        u8 cls[2] = {0, 0};
        u8 reg[2] = {0, 0};
        u8 floats = 0;            // (ARM64) how many floating-point registers
        bool by_address = false;  // (ARM64) the address of a copy
        bool packed = false;      // (Apple) less than 8 bytes on the stack
        bool quad = false;        // (ARM64) a long double: ftlc's has the precision of double, others' 128 bits
        u32 at = 0;  // on the stack: how many bytes before it
        Type* t = nullptr;
        Vec<Piece> pieces;
    };
    struct CallLayout {
        Vec<ArgPlace> args;
        ArgPlace ret;
        usize stack_words = 0;
        usize sse_used = 0, gp_used = 0;
        usize before_result = 0;  // arguments in front of the result's address
    };
    struct VariadicCall {
        Func* fn;
        Type* sig;
        usize named;  // how many arguments stand before the '...'
        bool this_first;
    };
    bool plain_copy(Type* t);
    bool passed_by_value(const Type* p);
    bool needs_marshalling(const Type* fty, usize from);
    ArgPlace classify_arg(Type* t);
    CallLayout call_layout(const Vec<Type*>& args, Type* ret, usize named = ~usize{0});
    ArgPlace windows_arg(Type* t);
    CallLayout windows_layout(const Vec<Type*>& args, Type* ret);
    Expr* virtual_target_ = nullptr;  // the function that call_variadic_virtual calls
    bool this_first_ = false;  // (Windows: a virtual function gets 'this', then the address of its struct)
    void dll_main(Func* start);
    bool systems_own(StringView n);
    static bool builtin_in_c(StringView n);
    bool packs_stack(const Type* fty, usize from);
    Expr* stack_word(Var* a, u32 bytes, Type* t);
    usize assemble_text(StringView text);
    Func* naked(StringView name, Type* ret, ListRef<Type*> ps, StringView text, bool nothrow = false);
    Func* naked(StringView name, Type* ret, ListRef<Type*> ps, const Vec<u32>& code, bool nothrow = false);
    void tls_descriptor();
    Func* keeping_registers(Func* f);
    usize stub_code(Func* half, bool throws);
    struct VaPlace {
        int c0 = 0, c1 = 0, flags = 0;
        bool none = false;
    };
    VaPlace va_place(Type* t);
    Func* indirect_call();
    Func* entry_common();
    Func* jump_to_address(const String& shape);
    Expr* word_of(Var* a, usize k, Type* t);
    Expr* piece_of(Var* value, const Piece& p);
    Expr* copy_value(Expr* to, Expr* from, Type* t);
    void marshal_call(
        Func* d, Type* fty, usize first, usize end, Expr* target = nullptr, usize named = ~usize{0});
    void direct_call(Func* d, Type* fty, usize first, usize end, Expr* target = nullptr);
    Func* entry_stub(Func* f);
    Expr* call_variadic_virtual(Func* f, Vec<Expr*>& args, SrcLoc loc);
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
    bool long_double_in(const Type* t);
    bool shares_long_double(const Type* fn);
    void refuse_long_double(SrcLoc loc, StringView name);
    void check_long_double(Func* d, const Type* fn, Expr* target);
    Func* reads_double(Func* f);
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
    bool has_wrapper(StringView n);
    int system_declares(const Entry* e) const;
    Func* beside_builtin(Func* f, const Entry& was);
    String symbol_of(const Func* f) const;
    bool replace_runtime();
    static void visibility(const LexResult& lx, usize from, bool cxx);
    static void blocks(LexResult& lx, usize from);
    Type* block_pointer(Type* to);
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
    // C++ across files: classes/tables.cpp.
    // The last three: -fabi=gnu, a class with virtual bases.
    struct ClassTable { Type* c; Var* g; Type* whole = nullptr; u32 word = 0; i32 node = -1; u32 base = 0; };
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
    bool by_wrapper(const Var* v, const String& name, const UnorderedSet<String>& in) const;
    void import_thread_local(Var* v, const String& name);
    void export_thread_local(Var* v, const String& name);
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
    Var* gnu_outside(const String& symbol);
    Var* gnu_type(Type* c);
    Var* gnu_type_info(Type* t);
    Expr* gnu_typeid(Type* t, Type* as, SrcLoc loc);
    Expr* gnu_bad(const char* symbol, SrcLoc loc);
    Expr* gnu_cast(Type* from, Type* to, Var* p);
    void gnu_member_call(Expr* b, Type* mt);
    Expr* gnu_member_cast(Expr* e, Type* to, i64 delta);
    void gnu_member_data(Var* g, u32 off, const Expr* e);
    bool gnu_member_slot(i64 id, i64& word);
    bool gnu_has_member(Type* t);
    Expr* gnu_nulls(Expr* obj);
    void gnu_image(Var* g);
    // C++ symbols as g++ has them (abi/symbols.cpp).
    struct GnuSymbol {
        String r;
        Vec<String> seen;
        Vec<u32> tags;
    };  // (tags: abi_tag names of the namespaces that r mentions)
    Type* float128_type();
    Expr* with_type(Expr* e, Type* t);
    u32 class_tag(StructDef* sd, TemplateDef* td);
    static u32 abi_tag(const LexResult& lx, usize at);
    String gnu_tags(Type* of, StructDef* outer, u32 ns, const Func* f);
    bool gnu_ns(u32 ns, GnuSymbol& o);
    bool gnu_scope(StructDef* outer, u32 ns, GnuSymbol& o);
    bool gnu_nested(StructDef* outer, u32 ns) const;
    static const char* gnu_std_class(StructDef* sd);
    bool gnu_class_name(StructDef* sd, GnuSymbol& o);
    bool gnu_class(StructDef* sd, GnuSymbol& o);
    bool gnu_enum(const Type* t, const EnumDef& d, GnuSymbol& o);
    bool gnu_arg(const TArg& a, GnuSymbol& o);
    bool gnu_symbol_type(Type* t, GnuSymbol& o);
    bool gnu_own_name(Func* f, char part, GnuSymbol& o);
    String gnu_symbol(Func* f,
        char part = '1');  // of a constructor or destructor: '1' of a whole object, '2' of a part, '0' and frees it
    String gnu_symbol(Var* v);
    String gnu_twin(Func* f);
    Func* gnu_key(const Type* c) const;
    void other_form(Func* f);
    i64 gnu_slot(const Func* f);
    // Virtual bases (abi/tables.cpp).
    struct BaseNode { Type* t; i32 up; u32 off; bool virt, lost; i32 claimed; u32 paths; };
    struct WordBefore {
        Type* v;
        Func* f;
        Type* in = nullptr;
        u32 off = 0;
    };  // (f's class is in the virtual base 'in', at off)
    struct VttWord { Type* a; u32 base; i32 node; };
    struct VttPart { Type* t; u32 off; usize at; };
    struct VttForm { Vec<VttWord> words; Vec<VttPart> parts; Vec<Pair<i32, usize>> second; };
    Vec<BaseNode> base_nodes(Type* c, bool own);
    Pair<Type*, bool> primary_class(Type* c);
    bool nearly_empty(Type* c);
    void words_before_slots(Type* c, bool virt, Vec<WordBefore>& out);
    void vcalls(Type* c, Type* in, u32 off, Vec<WordBefore>& out);
    struct SlotRoot { i32 root, first; bool unused; };
    SlotRoot slot_root(const Vec<BaseNode>& ns, i32 i, usize slot, const std::function<i64(usize)>& at);
    u32 gnu_vbases(Type* st, u32& align, u32 align_as, u32 empties);
    bool gnu_moves(Func* m, Func* v);
    i64 base_place(const Vec<BaseNode>& ns, usize i, Type* whole, u32 base);
    i32 node_at(const Vec<BaseNode>& ns, Type* t, u32 off);
    usize gnu_owner(const Vec<BaseNode>& ns, usize i, Type* whole, u32 base);
    Pair<Var*, i64> gnu_table(Type* c, i32 node, Type* whole, u32 base);
    Vec<TableWord> gnu_words_virtual(const ClassTable& t);
    // All tables of a class are one variable, as in g++'s _ZTV symbol: parts in order, first: where the slots of each
    // begin, in bytes.
    struct TableGroup { Type* c; Var* g; Vec<ClassTable> parts; Vec<i64> first; };
    const TableGroup& gnu_group(Type* c);
    void gnu_fill_group(usize k);
    bool gnu_fill_next() {
        return ext().groups_filled_ < ext().groups_.size() && (gnu_fill_group(ext().groups_filled_++), true);
    }
    // What of a class other files call by name (abi/symbols.cpp).
    struct SharedName { const char* what; Type* c; Var* g; };
    bool gnu_offer(const String& name, Func* f, bool weak);
    bool gnu_shares();
    bool gnu_classes();
    void gnu_vthunks(Type* c);
    struct ThunkParts { Func* f; SlotTarget one; Func *slot, *deleter; i64 nv, vcall; };
    void gnu_thunk(const ThunkParts& x);
    void gnu_thunk(const ClassTable& t, Func* f, const SlotTarget& one, Func* slot, Func* deleter, i64 nv, i64 vcall);
    // Static variables of inline functions: g++'s guard beside ftlc's own.
    String gnu_local(Func* f, u32 name, const Var* v);
    Expr* gnu_static(u32 name, Var* v, Var* guard, Expr* init, Expr* done, SrcLoc loc);
    bool is_split(const Func* f) const;
    // exact_words/signature.cpp
    struct ExprPiece {
        String text;
        Type* type = nullptr;
        Vec<TArg> args;
        u32 ns = 0;
        bool with = false;  // <args>
    };
    struct TemplateSignature {
        Type* type = nullptr;
        Vec<i64> of_param;
        i64 head = 0, trailing = 0;
    };
    template <class Args> bool gnu_args(const Args& args, GnuSymbol& o, const TemplateSignature* s = nullptr);
    static constexpr i64 expr_base = dependent_value_mark - 1;
    static bool is_expr(i64 n) { return n <= expr_base && n > expr_base - 0x100000; }
    Type* named_type();
    bool not_in_declaration(usize to);
    Type* note_auto(const Type* declared, u8 cv, bool decltype_auto);
    Vec<ExprPiece> not_understood();
    bool mentions(usize from, usize to);
    int param_number(u32 sym);
    Vec<ExprPiece> read_list(Tok end);
    Vec<ExprPiece> read_primary();
    Vec<ExprPiece> read_postfix();
    Vec<ExprPiece> read_member_of(usize at);
    Vec<ExprPiece> read_unary();
    Vec<ExprPiece> read_binary(int least);
    Vec<ExprPiece> read_ternary();
    Vec<ExprPiece> read_comma();
    Vec<ExprPiece> read_concept(bool of_param);
    i64 keep_expr(Vec<ExprPiece>&& s);
    bool note_size(i64& n);
    bool note_value(Vec<TArg>& v, bool type_param);
    Type* note_decltype();
    void note_constraints(TemplateDef* td);
    const TemplateSignature* template_signature(TemplateDef* td);
    bool gnu_expr(i64 id, GnuSymbol& o);
    String expr_key(i64 id);
    bool gnu_dep_name(Type* t, const String& key, GnuSymbol& o);
    bool gnu_dep(Type* t, GnuSymbol& o);
    bool gnu_template(TemplateDef* td, GnuSymbol& o);
    const TemplateSignature* gnu_pattern(const Func* f);
    Func* gnu_part(Func* f);
    void gnu_import_split(Func* f);
    Expr* gnu_adjusted(Var* p, SrcLoc loc);
    const VttForm& vtt_form(Type* c);
    Var* vtt_var(Type* c);
    Var* vtt_next();
    Expr* vtt_address(Type* c, Expr* obj);
    Expr* gnu_enter(Type* cls, Expr* self, Var* sub);
    Expr* gnu_pass(Type* base, Expr* arg);
    Expr* gnu_vbase(Expr* obj, const VBase& v);
    Expr* gnu_caught(Var* p, Var* code, SrcLoc loc);
    Expr* gnu_store(Type* c, Expr* obj);
    Func* gnu_deleter(const ClassTable& t, u32 at);
    Vec<TableWord> gnu_words(const ClassTable& t);
    Expr* gnu_delete(Type* t, Var* p, Expr* old, SrcLoc loc);
    // Exceptions with g++'s library: library_exceptions/throw.cpp.
    struct MachineCode { String bytes; Vec<Program::AsmRef> refs; };
    struct CodeFrame { Func* f; i64 size; Var* lsda; bool saves; };
    bool has_frames();
    Func* gnu_fn(const char* symbol, Type* ret, ListRef<Type*> ps);
    Expr* gnu_call(const char* symbol, Type* ret, ListRef<Type*> ps, Vec<Expr*> args, SrcLoc loc);
    Expr* gnu_globals(SrcLoc loc);
    Expr* gnu_header(Expr* obj, SrcLoc loc);
    Expr* gnu_exc_alloc(Var* p, Type* t, SrcLoc loc);
    Expr* gnu_thrown(Var* p, Type* t, SrcLoc loc);
    Expr* gnu_rethrow(SrcLoc loc);
    Expr* gnu_caught_object(Type* base, SrcLoc loc);
    Expr* gnu_held(Expr* obj, SrcLoc loc);
    Expr* gnu_count(Expr* obj, bool more, SrcLoc loc);
    Expr* gnu_rethrow_held(Expr* held, Type* pt, SrcLoc loc);
    Expr* gnu_begin_catch(SrcLoc loc);
    Expr* gnu_end_catch(SrcLoc loc);
    void gnu_exc_finish();
    void code_text(MachineCode& c, StringView text);
    void code_call(MachineCode& c, Func* f);
    Func* code_frame(StringView name, Type* ret, ListRef<Type*> ps, MachineCode&& c, Var* lsda, bool saves);
    Func* gnu_half(const char* name, bool takes);
    Var* gnu_lsda(bool saves);
    Func* gnu_jump(const String& shape, Type* ret, ListRef<Type*> ps, usize stack, const char* reg);
    Func* gnu_icall(const char* text, ListRef<Type*> ps);
    Func* gnu_jump(const String& shape, Type* ret, ListRef<Type*> ps, usize stack, u32 ints);
    Func* gnu_icall(const Vec<u32>& code, ListRef<Type*> ps);
    Var* gnu_lsda();
    void gnu_left(MachineCode& c, const Vec<u32>& otherwise);
    bool lets_exceptions_out(const Func* f);
    Func* gnu_entry(Func* f, usize k);
    Func* gnu_entry_common();
    Func* gnu_raise_as(Type* result);
    Var* gnu_frames();
    void gnu_raise(MachineCode& c, const char* at);
    bool gnu_frame_table();
    static void rename_std(LexResult& lx, usize from);
    static void add_coroutines(LexResult& lx, usize from);
    isize other_std_ns() const;
    Type* other_std_type(StringView name, const char* header, SrcLoc loc);
    int std_ordering_kind(const Type* t) const;
    Expr* std_ordering_in(Expr* e);
    bool own_library(const Entry* e) const;
    Expr* std_handle(SrcLoc loc);
    void unit_inline();  // objects/unit.cpp
    Func* library_builtin(StringView name, SrcLoc loc) {
        if (name.starts_with("coro_")) return rt_func("__ftl_x_" + String(name));
        // (the C function itself, also where the library's header put overloads beside it)
        const auto c = ext().c_functions_.find(interner().intern(String(name)));
        return c != ext().c_functions_.end() ? c->second : complex_function(name, loc);
    }
    Func* beside_library(Func* f, const Entry& was);
    Expr* std_ordering_out(Expr* e, Type* as = nullptr);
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
        UnorderedMap<u32, Func*> complex_functions_, c_functions_;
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
        UnorderedMap<String, Var*> gnu_vars_;
        std::map<StructDef*, Var*> gnu_types_;  // (its places stay when others are added)
        Func* gnu_cast_ = nullptr;
        std::map<String, Var*> gnu_infos_;
        Vec<Pair<Var*, String>> gnu_infos_named_;  // their symbols
        usize gnu_infos_done_ = 0;
        bool gnu_name_done_ = false;
        UnorderedMap<StringView, Func*> gnu_bad_;
        UnorderedMap<u32, u32> ns_tags_;  // namespace, function -> abi_tag
        UnorderedMap<const Func*, u32> fn_tags_;
        UnorderedMap<const StructDef*, u32> class_tags_;
        UnorderedMap<String, Type*> blocks_;                     // by the function's type
        UnorderedMap<const StructDef*, Type*> block_functions_;  // and back
        std::map<StructDef*, Pair<Type*, bool>> primaries_;
        std::map<StructDef*, VttForm> vtt_forms_;
        std::map<StructDef*, Var*> vtt_vars_;
        std::map<const Func*, Pair<Var*, Var*>>
            vtts_;  // constructors, destructors: 'this', where the addresses of its tables are
        std::map<const Var*, Expr*> parts_;  // the object a pointer was made from
        Var* vtt_next_ = nullptr;
        std::deque<TableGroup> groups_;
        std::map<StructDef*, usize> group_of_;
        usize groups_filled_ = 0;
        std::set<const Func*> gnu_seen_;
        std::set<String> gnu_thunks_;
        Vec<SharedName> gnu_shared_;  // by which every file has the same: tables, VTTs, type_info
        usize gnu_shared_done_ = 0;
        std::set<StructDef*> gnu_vthunks_done_;
        Vec<ThunkParts> gnu_pending_;
        usize gnu_pending_done_ = 0;
        Vec<Pair<Var*, String>> gnu_guards_;
        usize gnu_guards_done_ = 0;
        Func* gnu_guard_[2] = {};
        bool no_gt_ = false, deeper_ = false;
        usize first_ = 0, last_ = 0;
        std::deque<Vec<ExprPiece>> exprs_;
        std::map<const TemplateDef*, TemplateSignature> signatures_;
        Type* gnu_in_pattern_ = nullptr;
        UnorderedMap<const Func*, u32> labels_;  // functions declared with asm("name")
        UnorderedSet<const Func*> this_first_;   // entries for class tables whose struct's address comes after 'this'
        UnorderedSet<const Func*> wrapped_;      // the program's declarations of what rt/system.c wraps
        bool gnu_expands_ = false;
        Vec<Pair<usize, Func*>> outs_;
        UnorderedMap<String, Func*> gnu_fns_, gnu_drops_;
        UnorderedSet<const StructDef*> no_long_double_;  // nothing in them leads to one (long_double_in)
        Vec<CodeFrame> frames_;
        usize frames_filled_ = 0;
        Var* frame_table_ = nullptr;
        Var* lsda_[2] = {};
    };
    State& ext() const { return prog_.plugin.as<State>(); }
};

}

// Constructors and destructors, and the functions that stand for them outside.
inline bool Ftlx::gives_this(const ProgramExt& x, const Func* f) {
    return (f->cls && f->cls->is_struct() && (f->is_ctor || f->method == S_dtor)) || x.gives_this.contains(f);
}
inline Ftlx::ProgramExt& ext(const Program& p) { return p.plugin.as<PluginParser::State>(); }
}
