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
    void ftlx_note_global(Var* g, bool is_inline);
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
    // C++ across files: classes.cpp.
    // The last three: -fabi=gnu, a class with virtual bases.
    struct FtlxTable { Type* c; Var* g; Type* whole = nullptr; u32 word = 0; i32 node = -1; u32 base = 0; };
    // Vcall: also what the class table has that many bytes before the first slot.
    struct FtlxOne : Plugin::Overrider { i64 delta = 0, vcall = 0; };
    struct FtlxThrown { Type* t; Var* g; };
    struct FtlxCallable { Var* g; Func *manage, *call; i64 number; };
    String ftlx_cxx_name(Func* f, bool library = false);
    Var* ftlx_type(Type* t);
    // Templates: templates.cpp.
    bool ftlx_everywhere(const Func* f) const;
    // members and friends that are inline only by their declaration in the class: upstream forgets it, and its optimizer decides by that
    void ftlx_note_inline(const Func* f, bool is_inline) { if (is_inline && f && Plugin::class_tables && !in_runtime()) ext().inline_.insert(f); }
    void ftlx_note_special(Func* f, bool is_inline);
    void ftlx_note_special(Func* f, usize from);
    bool ftlx_note_special(Type* cls, Var* v, usize from);
    void ftlx_define_special(TemplateDef* m, const Vec<TArg>& args);
    Func* ftlx_instantiated(Func* f);
    bool ftlx_instantiates(Func* m);
    bool ftlx_for_others(const Func* f) const;
    bool ftlx_instantiate_member(usize at);
    void ftlx_instantiate(Type* cls, u32 name, Type* fty);
    bool ftlx_instantiate(TemplateDef* m, const Vec<TArg>& args);
    void ftlx_instantiate(u32 name);
    // Names: cxx_names.cpp.
    struct FtlxEnum { StructDef* owner; Func* fn; u32 name, nth; };
    void ftlx_note_enum(const Type* t, StructDef* owner, u32 name);
    void ftlx_note_typedef(const Type* t, u32 name);
    void ftlx_note_inst(const Func* f, const Vec<TArg>& args);
    void ftlx_note_member(const Var* v, StructDef* sd, u32 name);
    void ftlx_note_instance(const Func* f, const Var* v, TemplateDef* td, const Vec<TArg>& args);
    void ftlx_note_var_inst(const Var* v, TemplateDef* td, const Vec<TArg>& args);
    bool ftlx_put_ns(u32 ns, String& r);
    bool ftlx_put_local(Func* f, u32 name, u32 nth, String& r);
    bool ftlx_put_class(StructDef* sd, String& r);
    bool ftlx_put_enum(const Type* t, const EnumDef& d, String& r);
    bool ftlx_put_template(TemplateDef* td, String& r);
    bool ftlx_put_arg(const TArg& a, String& r);
    template <class Args> bool ftlx_put_args(const Args& args, String& r);
    bool ftlx_put_type(Type* t, String& r);
    bool ftlx_put_func(Func* f, String& r);
    bool ftlx_put_var(Var* v, String& r);
    String ftlx_key_of(const Func* f);  // cxx_names.cpp
    String ftlx_key_of(const Var* v);
    bool ftlx_exports(const String& name) const;
    bool ftlx_share(Var* v, const String& name);
    bool ftlx_cxx_variables();
    void ftlx_touch_import(const String& name);
    void ftlx_touch_export(const String& name);
    void ftlx_once_list(Vec<Stmt*>& from, bool tls);
    Func* ftlx_std_init();
    void ftlx_init_once();
    Var* ftlx_table(Type* c, u32 word);
    Pair<Var*, i64> ftlx_word_table(Type* c, u32 word);
    Expr* ftlx_store_words(Type* c, Expr* obj);
    Expr* ftlx_entry_of(Expr* table, i64 k);
    struct FtlxWord {  // a number, or a function's address
        i64 v = 0;
        Func* f = nullptr;
        Var* g = nullptr;
        FtlxWord(Var* x) : g(x) {}
        FtlxWord(i64 n) : v(n) {}
        FtlxWord(int n) : v(n) {}
        FtlxWord(Func* g) : f(g) {}
    };
    Expr* ftlx_place(Type* from, Var* p, SrcLoc loc);
    Func* ftlx_slot(const FtlxTable& t, Func* f, FtlxOne* out = nullptr);
    void ftlx_data_words(Var* g, const Vec<FtlxWord>& w);
    void ftlx_put_typeid(Var* g, u32 at, Type* t);
    Func* ftlx_own_delete(Type* c, bool destroying);
    void ftlx_fill_table(FtlxTable t);
    Expr* ftlx_exc_alloc(Var* p, Type* t, SrcLoc loc);
    int ftlx_exc_number(int id);
    void ftlx_fill_thrown(FtlxThrown x);
    static bool ftlx_may_raise(const Func* f);
    void ftlx_exc_finish();
    void ftlx_exc_aside();
    void ftlx_exc_outside();
    void ftlx_exc_current();
    Expr* ftlx_callable(Type* cls, Type* fty, i64 number);
    void ftlx_callable_entry(Func* d, Stmt* body, usize entry);
    void ftlx_call_address(Func* h, Type* fty, usize n, Expr* target);
    void ftlx_finish_polymorphism();
    bool ftlx_image(Var* g, bool write);
    bool ftlx_has_words(Type* t);
    void ftlx_finish();
    String ftlx_own_name(Func* f, bool library = false);
    bool ftlx_put_dep(Type* t, String& r);
    Expr* ftlx_call_with(Func* to, const Vec<Expr*>& args);
    Func* ftlx_adjuster(const String& name, Func* f, const FtlxOne& one);
    Var* ftlx_gnu_outside(const String& symbol);
    Var* ftlx_gnu_type(Type* c);
    Var* ftlx_gnu_type_info(Type* t);
    Expr* ftlx_gnu_typeid(Type* t, Type* as, SrcLoc loc);
    Expr* ftlx_gnu_bad_typeid(SrcLoc loc);
    Expr* ftlx_gnu_cast(Type* from, Type* to, Var* p);
    void ftlx_gnu_member_call(Expr* b, Type* mt);
    Expr* ftlx_gnu_member_cast(Expr* e, Type* to, i64 delta);
    void ftlx_gnu_member_data(Var* g, u32 off, const Expr* e);
    bool ftlx_gnu_member_slot(i64 id, i64& word);
    bool ftlx_gnu_has_member(Type* t);
    Expr* ftlx_gnu_nulls(Expr* obj);
    void ftlx_gnu_image(Var* g);
    // C++ symbols as g++ has them (itanium.cpp).
    struct FtlxSymbol { String r; Vec<String> seen; Vec<u32> tags; };  // (tags: abi_tag names of the namespaces that r mentions)
    Type* ftlx_float128();
    Expr* ftlx_as(Expr* e, Type* t);
    u32 ftlx_class_tag(StructDef* sd, TemplateDef* td);
    static u32 ftlx_abi_tag(const LexResult& lx, usize at);
    String ftlx_gnu_tags(Type* of, StructDef* outer, u32 ns, const Func* f);
    bool ftlx_gnu_ns(u32 ns, FtlxSymbol& o);
    bool ftlx_gnu_scope(StructDef* outer, u32 ns, FtlxSymbol& o);
    bool ftlx_gnu_nested(StructDef* outer, u32 ns) const;
    static const char* ftlx_gnu_std_class(StructDef* sd);
    bool ftlx_gnu_class_name(StructDef* sd, FtlxSymbol& o);
    bool ftlx_gnu_class(StructDef* sd, FtlxSymbol& o);
    bool ftlx_gnu_enum(const Type* t, const EnumDef& d, FtlxSymbol& o);
    bool ftlx_gnu_arg(const TArg& a, FtlxSymbol& o);
    bool ftlx_gnu_symbol_type(Type* t, FtlxSymbol& o);
    bool ftlx_gnu_own_name(Func* f, char part, FtlxSymbol& o);
    String ftlx_gnu_symbol(Func* f, char part = '1');  // of a constructor or destructor: '1' of a whole object, '2' of a part, '0' and frees it
    String ftlx_gnu_symbol(Var* v);
    String ftlx_gnu_twin(Func* f);
    void ftlx_other_form(Func* f);
    i64 ftlx_gnu_slot(const Func* f);
    // Virtual bases (gnu.cpp).
    struct FtlxNode { Type* t; i32 up; u32 off; bool virt, lost; i32 claimed; u32 paths; };
    struct FtlxNeg { Type* v; Func* f; Type* in = nullptr; u32 off = 0; };  // (f's class is in the virtual base 'in', at off)
    struct FtlxVttWord { Type* a; u32 base; i32 node; };
    struct FtlxVttPart { Type* t; u32 off; usize at; };
    struct FtlxVtt { Vec<FtlxVttWord> words; Vec<FtlxVttPart> parts; Vec<Pair<i32, usize>> second; };
    Vec<FtlxNode> ftlx_nodes(Type* c, bool own);
    Pair<Type*, bool> ftlx_primary(Type* c);
    bool ftlx_nearly_empty(Type* c);
    void ftlx_negative(Type* c, bool virt, Vec<FtlxNeg>& out);
    void ftlx_vcalls(Type* c, Type* in, u32 off, Vec<FtlxNeg>& out);
    struct FtlxSlot { i32 root, first; bool unused; };
    FtlxSlot ftlx_slot_of(const Vec<FtlxNode>& ns, i32 i, usize slot, const std::function<i64(usize)>& at);
    u32 ftlx_gnu_vbases(Type* st, u32& align, u32 align_as, u32 empties);
    bool ftlx_gnu_moves(Func* m, Func* v);
    i64 ftlx_mapped(const Vec<FtlxNode>& ns, usize i, Type* whole, u32 base);
    i32 ftlx_node_at(const Vec<FtlxNode>& ns, Type* t, u32 off);
    usize ftlx_gnu_owner(const Vec<FtlxNode>& ns, usize i, Type* whole, u32 base);
    Pair<Var*, i64> ftlx_gnu_table(Type* c, i32 node, Type* whole, u32 base);
    Vec<FtlxWord> ftlx_gnu_words_virtual(const FtlxTable& t);
    // All tables of a class are one variable, as in g++'s _ZTV symbol: parts in order, first: where the slots of each begin, in bytes.
    struct FtlxGroup { Type* c; Var* g; Vec<FtlxTable> parts; Vec<i64> first; };
    const FtlxGroup& ftlx_gnu_group(Type* c);
    void ftlx_gnu_fill_group(usize k);
    bool ftlx_gnu_fill_next() { return ext().groups_filled_ < ext().groups_.size() && (ftlx_gnu_fill_group(ext().groups_filled_++), true); }
    // What of a class other files call by name (itanium.cpp).
    struct FtlxShared { const char* what; Type* c; Var* g; };
    bool ftlx_gnu_offer(const String& name, Func* f, bool weak);
    bool ftlx_gnu_shares();
    bool ftlx_gnu_classes();
    void ftlx_gnu_vthunks(Type* c);
    struct FtlxThunk { Func* f; FtlxOne one; Func *slot, *deleter; i64 nv, vcall; };
    void ftlx_gnu_thunk(const FtlxThunk& x);
    void ftlx_gnu_thunk(const FtlxTable& t, Func* f, const FtlxOne& one, Func* slot, Func* deleter, i64 nv, i64 vcall);
    // Static variables of inline functions: g++'s guard beside ftlc's own.
    String ftlx_gnu_local(Func* f, u32 name, const Var* v);
    Expr* ftlx_gnu_static(u32 name, Var* v, Var* guard, Expr* init, Expr* done, SrcLoc loc);
    bool ftlx_split(const Func* f) const;
    // signature.cpp
    struct FtlxPiece {
        String text;
        Type* type = nullptr;
        Vec<TArg> args;
        u32 ns = 0;
        bool with = false;  // <args>
    };
    struct FtlxSignature {
        Type* type = nullptr;
        Vec<i64> of_param;
        i64 head = 0, trailing = 0;
    };
    template <class Args> bool ftlx_gnu_args(const Args& args, FtlxSymbol& o, const FtlxSignature* s = nullptr);
    static constexpr i64 ftlx_expr_base = dependent_value_mark - 1;
    static bool ftlx_is_expr(i64 n) { return n <= ftlx_expr_base && n > ftlx_expr_base - 0x100000; }
    Type* ftlx_named_type();
    bool ftlx_elsewhere(usize to);
    Type* ftlx_note_auto(const Type* declared, u8 cv, bool decltype_auto);
    Vec<FtlxPiece> ftlx_unread();
    bool ftlx_mentions(usize from, usize to);
    int ftlx_param_number(u32 sym);
    Vec<FtlxPiece> ftlx_list(Tok end);
    Vec<FtlxPiece> ftlx_primary();
    Vec<FtlxPiece> ftlx_postfix();
    Vec<FtlxPiece> ftlx_unary();
    Vec<FtlxPiece> ftlx_binary(int least);
    Vec<FtlxPiece> ftlx_ternary();
    Vec<FtlxPiece> ftlx_comma();
    Vec<FtlxPiece> ftlx_concept(bool of_param);
    i64 ftlx_keep(Vec<FtlxPiece>&& s);
    bool ftlx_note_size(i64& n);
    bool ftlx_note_value(Vec<TArg>& v, bool type_param);
    Type* ftlx_note_decltype();
    void ftlx_note_constraints(TemplateDef* td);
    const FtlxSignature* ftlx_signature(TemplateDef* td);
    bool ftlx_gnu_expr(i64 id, FtlxSymbol& o);
    String ftlx_expr_key(i64 id);
    bool ftlx_gnu_dep_name(Type* t, const String& key, FtlxSymbol& o);
    bool ftlx_gnu_dep(Type* t, FtlxSymbol& o);
    bool ftlx_gnu_template(TemplateDef* td, FtlxSymbol& o);
    const FtlxSignature* ftlx_gnu_pattern(const Func* f);
    Func* ftlx_gnu_part(Func* f);
    void ftlx_gnu_import_split(Func* f);
    Expr* ftlx_gnu_adjusted(Var* p, SrcLoc loc);
    const FtlxVtt& ftlx_vtt_form(Type* c);
    Var* ftlx_vtt_var(Type* c);
    Var* ftlx_vtt_next();
    Expr* ftlx_vtt(Type* c, Expr* obj);
    Expr* ftlx_gnu_enter(Type* cls, Expr* self, Var* sub);
    Expr* ftlx_gnu_pass(Type* base, Expr* arg);
    Expr* ftlx_gnu_vbase(Expr* obj, const VBase& v);
    Expr* ftlx_gnu_caught(Var* p, Var* code, SrcLoc loc);
    Expr* ftlx_gnu_store(Type* c, Expr* obj);
    Func* ftlx_gnu_deleter(const FtlxTable& t, u32 at);
    Vec<FtlxWord> ftlx_gnu_words(const FtlxTable& t);
    Expr* ftlx_gnu_delete(Type* t, Var* p, Expr* old, SrcLoc loc);
    // Exceptions with g++'s library: throw.cpp.
    struct FtlxCode { String bytes; Vec<Program::AsmRef> refs; };
    struct FtlxFrame { Func* f; i64 size; Var* lsda; bool saves; };
    bool ftlx_frames();
    Func* ftlx_gnu_fn(const char* symbol, Type* ret, ListRef<Type*> ps);
    Expr* ftlx_gnu_call(const char* symbol, Type* ret, ListRef<Type*> ps, Vec<Expr*> args, SrcLoc loc);
    Expr* ftlx_gnu_globals(SrcLoc loc);
    Expr* ftlx_gnu_header(Expr* obj, SrcLoc loc);
    Expr* ftlx_gnu_exc_alloc(Var* p, Type* t, SrcLoc loc);
    Expr* ftlx_gnu_thrown(Var* p, Type* t, SrcLoc loc);
    Expr* ftlx_gnu_rethrow(SrcLoc loc);
    Expr* ftlx_gnu_caught_object(Type* base, SrcLoc loc);
    Expr* ftlx_gnu_held(Expr* obj, SrcLoc loc);
    Expr* ftlx_gnu_count(Expr* obj, bool more, SrcLoc loc);
    Expr* ftlx_gnu_rethrow_held(Expr* held, Type* pt, SrcLoc loc);
    Expr* ftlx_gnu_begin_catch(SrcLoc loc);
    Expr* ftlx_gnu_end_catch(SrcLoc loc);
    void ftlx_gnu_exc_finish();
    void ftlx_code_text(FtlxCode& c, StringView text);
    void ftlx_code_call(FtlxCode& c, Func* f);
    Func* ftlx_code_frame(StringView name, Type* ret, ListRef<Type*> ps, FtlxCode&& c, Var* lsda, bool saves);
    Func* ftlx_gnu_half(const char* name, bool takes);
    Var* ftlx_gnu_lsda(bool saves);
    Func* ftlx_gnu_jump(const String& shape, Type* ret, ListRef<Type*> ps, usize stack, const char* reg);
    Func* ftlx_gnu_icall(const char* text, ListRef<Type*> ps);
    bool ftlx_leaves(const Func* f);
    Func* ftlx_gnu_entry(Func* f, usize k);
    Func* ftlx_gnu_entry_common();
    Func* ftlx_gnu_raise_as(Type* result);
    Var* ftlx_gnu_frames();
    void ftlx_gnu_raise(FtlxCode& c, const char* at);
    bool ftlx_gnu_frame_table();
    static void ftlx_other_std(LexResult& lx, usize from);
    isize ftlx_std_ns() const;
    Type* ftlx_std_type(StringView name, const char* header, SrcLoc loc);
    int ftlx_ordering_kind(const Type* t) const;
    Expr* ftlx_ordering_in(Expr* e);
    bool ftlx_own_library(const Entry* e) const;
    Expr* ftlx_std_handle(SrcLoc loc);
    void ftlx_unit_inline();  // unit.cpp
    Func* ftlx_builtin_function(StringView name, SrcLoc loc) {
        return name.starts_with("coro_") ? ftlx_rt("__ftl_x_" + String(name)) : ftlx_complex_function(name, loc);
    }
    Func* ftlx_beside_library(Func* f, const Entry& was);
    Expr* ftlx_ordering_out(Expr* e, Type* as = nullptr);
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
        UnorderedMap<const Var*, u32> var_ns_;  // FTLC's name of a variable leaves its namespace out
        bool dynamic_started_ = false, thread_tls_ = false, no_libc_started_ = false;
        Func *main_ = nullptr, *begin_ = nullptr;
        UnorderedSet<const Func*> settled_;
        UnorderedSet<String> math_;
        UnorderedMap<u32, Func*> complex_functions_;
        UnorderedSet<const void*> exported_;
        UnorderedSet<String> wanted_, offered_;
        UnorderedMap<const Func*, Pair<usize, usize>> built_;  // of a dispatcher: how many functions and base classes it was made for, + 1
        Vec<FtlxTable> tables_;
        Vec<FtlxThrown> thrown_;
        Vec<FtlxCallable> new_callables_;
        UnorderedMap<String, Var*> callables_;
        usize filled_ = 0, thrown_filled_ = 0, callables_filled_ = 0, scanned_ = 0, seen_globals_ = 0;
            bool marking_ = false;
        Var* caught_ = nullptr;
        Func* release_ = nullptr;
        UnorderedMap<StructDef*, bool> words_;
        UnorderedMap<u32, Var*> by_name_;
        UnorderedSet<const Var*> settled_vars_, inline_vars_, std_vars_, once_;
        UnorderedSet<const Var*> late_members_;  // static members with their value outside the class, constants declared extern: other files may not know it
        UnorderedMap<String, Var*> type_vars_;
        UnorderedMap<Var*, Type*> typeids_;
        UnorderedMap<const Func*, bool> specials_;  // explicit specializations: inline?
        UnorderedSet<const Func*> inline_;
        UnorderedSet<const Func*> instances_;  // explicitly instantiated here: for the other files
        bool instantiates_ = false;  // functions inside such a class were made
        UnorderedMap<const Type*, FtlxEnum> enums_;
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
        Func* gnu_bad_typeid_ = nullptr;
        UnorderedMap<u32, u32> ns_tags_;  // namespace, function -> abi_tag
        UnorderedMap<const Func*, u32> fn_tags_;
        UnorderedMap<const StructDef*, u32> class_tags_;
        std::map<StructDef*, Pair<Type*, bool>> primaries_;
        std::map<StructDef*, FtlxVtt> vtt_forms_;
        std::map<StructDef*, Var*> vtt_vars_;
        std::map<const Func*, Pair<Var*, Var*>> vtts_;  // constructors, destructors: 'this', where the addresses of its tables are
        std::map<const Var*, Expr*> parts_;  // the object a pointer was made from
        Var* vtt_next_ = nullptr;
        std::deque<FtlxGroup> groups_;
        std::map<StructDef*, usize> group_of_;
        usize groups_filled_ = 0;
        std::set<const Func*> gnu_seen_;
        std::set<String> gnu_thunks_;
        Vec<FtlxShared> gnu_shared_;  // by which every file has the same: tables, VTTs, type_info
        usize gnu_shared_done_ = 0;
        std::set<StructDef*> gnu_vthunks_done_;
        Vec<FtlxThunk> gnu_pending_;
        usize gnu_pending_done_ = 0;
        Vec<Pair<Var*, String>> gnu_guards_;
        usize gnu_guards_done_ = 0;
        Func* gnu_guard_[2] = {};
        bool no_gt_ = false, deeper_ = false;
        usize first_ = 0, last_ = 0;
        std::deque<Vec<FtlxPiece>> exprs_;
        std::map<const TemplateDef*, FtlxSignature> signatures_;
        Type* gnu_in_pattern_ = nullptr;
        UnorderedMap<const Func*, u32> labels_;  // functions declared with asm("name")
        bool gnu_expands_ = false;
        Vec<Pair<usize, Func*>> outs_;
        UnorderedMap<String, Func*> gnu_fns_, gnu_drops_;
        Vec<FtlxFrame> frames_;
        usize frames_filled_ = 0;
        Var* frame_table_ = nullptr;
        Var* lsda_[2] = {};
    };
    State& ext() const { return prog_.plugin.as<State>(); }
};

}

inline Ftlx::ProgramExt& ext(const Program& p) { return p.plugin.as<PluginParser::State>(); }
}
