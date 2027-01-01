// C++ across separately compiled files (Plugin::class_tables). Upstream numbers classes, exception types and the callables
// in std::function over the whole program. Here an object, an exception and a std::function hold the address of a constant
// record instead, and what two files have to agree on goes by name.
// During constant evaluation upstream's class numbers stay; ftlx_image() replaces them in the finished data.
#include "version.h"

namespace Ftl {
namespace {

// (The two forms of classes, -fabi=gnu and -fabi=ftlc, don't fit together: their names differ, so nothing of one is taken for the other's.)
static String ftlx_form() { return String("@") + ftlc_public_version + (Plugin::itanium ? "-gnu" : ""); }
static String ftlx_versioned(String s) { return s + ftlx_form(); }

// The name other files know a C++ function by; empty if it is this file's own.
String PluginParser::ftlx_cxx_name(Func* f, bool library) {
    if (Plugin::itanium && cxx() && !f->link) {
        String s = ftlx_gnu_symbol(f);
        // Clang has no whole-object constructor of an abstract class.
        if (String twin = ftlx_offers(s) ? String() : ftlx_gnu_twin(f); !twin.empty() && ftlx_offers(twin)) return twin;
        if (!s.empty()) return s;
    }
    return ftlx_own_name(f, library);
}
String PluginParser::ftlx_own_name(Func* f, bool library) {
    String r;
    if (!cxx() || (f->runtime && (!library || f->c_runtime)) || f->link || !ftlx_put_func(f, r)) return "";
    return ftlx_versioned(r);
}

}
}
namespace Ftl {
namespace {

bool PluginParser::ftlx_exports(const String& name) const {
    if (Ftlx::dyn.shared || Ftlx::dyn.export_all || ext().wanted_.contains(name)) return true;
    return any_of(Ftlx::dyn.libs, [&](const Ftlx::Library& l) { return l.defines.contains(name); });
}

// Thread-locals: upstream makes all of a module's in one function, at a thread's first use of one. That function calls the
// same one of each module whose thread-locals this one uses.
static String ftlx_touch_name(const String& name) {
    // G++ calls it before each use too, if there is one.
    if (Plugin::itanium && !name.contains('@')) return "_ZTH" + (name.starts_with("_Z") ? name.substr(2) : std::to_string(name.size()) + name);
    return name.substr(0, name.find('@')) + ".touch" + ftlx_form();
}
void PluginParser::ftlx_touch_import(const String& name) {
    if (!cxx()) return;
    SrcLoc loc{};
    Func* f = internal_func(interner().intern("__ftlx_touch<" + name + ">"), void_type, {});
    f->is_noexcept = true;
    ext().optional.insert(ftlx_touch_name(name));  // (C code has none)
    ftlx_import(f, ftlx_touch_name(name));
    Func* lazy = tls_lazy_func(loc);
    Override in_lazy(fn_, lazy);
    Stmt* s = mk_stmt(StmtKind::If, loc);
    s->expr = bin(ExprKind::Ne, int_type, cast(func_address(f, loc), long_type), int_lit(0, long_type));
    s->body = expr_stmt(call(f, {}, loc), loc);
    lazy->body->list().push_back(s);
    ext().touches_.push_back(s);
}
void PluginParser::ftlx_touch_export(const String& name) {
    if (!cxx()) return;
    SrcLoc loc{};
    if (!ext().touch_) {
        ext().touch_ = internal_func(interner().intern("__ftlx_touch"), void_type, {});
        Func* lazy = tls_lazy_func(loc);
        Override in_f(fn_, ext().touch_);
        ext().touch_->body = block_of(
            {expr_stmt(when(bin(ExprKind::Eq, int_type, var_ref(tls_flag_, loc), int_lit(0, int_type, loc)), call(lazy, {}, loc), loc), loc)}, loc);
    }
    if (Ftlx::dyn.meets()) ftlx_unit_name(ftlx_touch_name(name), true, false);
    ext().exports.push_back({ftlx_touch_name(name), ftlx_id(ext().touch_)});
}

// Variables: definitions that several files may hold are used through their name, so that all use the first one loaded.
bool PluginParser::ftlx_share(Var* v, const String& name) {
    Ftlx::ProgramExt& x = ext();
    if (ext().exported_.contains(v) || x.var_imports.contains(v)) return false;
    if (v->undefined) {
        if (!v->referenced || !(Ftlx::dyn.shared || ext().offered_.contains(name))) return false;
        if (v->tls_undef) ftlx_touch_import(name);
        v->undefined = v->tls_undef = false;
        x.var_imports[v] = name;
        return true;
    }
    if (!ftlx_exports(name)) return false;
    ext().exported_.insert(v);
    if (Ftlx::dyn.meets()) ftlx_unit_name(name, true, false);
    x.var_exports.push_back({name, v});
    if (v->tls) x.shared_tls.insert(v);
    if (v->tls && ext().inline_vars_.contains(v) && !ext().std_vars_.contains(v)) ftlx_touch_export(name);
    return true;
}

bool PluginParser::ftlx_cxx_variables() {
    bool changed = false;
    for (; ext().seen_globals_ < prog_.globals.size(); ++ext().seen_globals_) {
        Var* v = prog_.globals[ext().seen_globals_];
        if (v) ext().by_name_[v->name] = v;
    }
    // Static members and variables in a namespace.
    for (usize i = 0; i < prog_.globals.size(); ++i) {
        Var* v = prog_.globals[i];
        if (!v || !v->global || v->alias || v->fold_only || ext().settled_vars_.contains(v) || ext().rt_vars_.contains(v)) continue;
        if (v->is_const && v->ty->is_scalar() && !v->undefined && !v->addr_taken && !ext().late_members_.contains(v)) continue;  // (every file knows the value)
        if (!v->undefined) ext().settled_vars_.insert(v);
        String n;
        if (ext().user_vars_.contains(v) || (v->undefined && !v->referenced) || !ftlx_put_var(v, n)) continue;
        const String symbol = Plugin::itanium ? ftlx_gnu_symbol(v) : String();
        if (ftlx_share(v, symbol.empty() ? ftlx_versioned(n) : symbol)) {
            changed = true;
            if (!ext().var_imports.contains(v)) ext().once_.insert(v);
        }
    }
    // Static variables of inline functions, with their guards.
    UnorderedMap<String, usize> count;
    for (const FnStatic& s : fn_statics_) {
        if (!s.fn || !s.var || s.var->tls || !ftlx_everywhere(s.fn) || !s.fn->body) continue;
        String f = ftlx_own_name(s.fn, true);
        if (f.empty()) continue;
        if (String symbol = Plugin::itanium ? ftlx_gnu_local(s.fn, s.name, s.var) : String(); !symbol.empty()) {
            changed |= ftlx_share(s.var, "_Z" + symbol);  // (its guard: ftlx_gnu_static)
            continue;
        }
        String n = f + "::" + String(interner().name(s.name));
        if (usize k = count[n]++) n += "#" + std::to_string(k);
        changed |= ftlx_share(s.var, n);
        if (auto it = ext().by_name_.find(interner().intern(String(interner().name(s.var->name)) + ".guard")); it != ext().by_name_.end())
            changed |= ftlx_share(it->second, n + ".guard");
    }
    if (Plugin::itanium) changed |= ftlx_gnu_shares();
    // typeid compares addresses.
    for (auto& [v, t] : ext().typeids_)
        if (String n = "typeid "; ftlx_put_type(t, n)) changed |= ftlx_share(v, ftlx_versioned(n));
    if (exc_active_)
        for (Var* v : {exc_active_, exc_obj_, exc_type_, exc_hobj_, exc_htype_, exc_parked_}) {
            v->referenced = true;
            ext().plain_tls.insert(v);
            changed |= ftlx_share(v, ftlx_versioned(String(interner().name(v->name))));
        }
    // Set before the constructor or destructor of a base with virtual bases is called: that may be in another file.
    if (vb_skip_flag_var_) {
        vb_skip_flag_var_->referenced = true;
        ext().plain_tls.insert(vb_skip_flag_var_);
        changed |= ftlx_share(vb_skip_flag_var_, ftlx_versioned(String(interner().name(vb_skip_flag_var_->name))));
    }
    if (Var* next = ext().vtt_next_) {
        ext().plain_tls.insert(next);
        changed |= ftlx_share(next, ftlx_versioned(String(interner().name(next->name))));
    }
    return changed;
}

// The global variable a statement of the start code sets.
static Var* ftlx_target(const Expr* e) {
    for (; e; e = e->kind == ExprKind::Call ? (e->cargs().empty() ? nullptr : e->cargs()[0]) : e->a) {
        if (e->kind == ExprKind::Var) return e->var && e->var->global ? e->var : nullptr;
        if (e->kind != ExprKind::Comma) continue;
        if (Var* v = ftlx_target(e->a)) return v;
        return ftlx_target(e->b);
    }
    return nullptr;
}

// Runs only the part of the start code that makes the C++ library's variables.
Func* PluginParser::ftlx_std_init() {
    if (ext().std_init_) return ext().std_init_;
    SrcLoc loc{};
    ext().std_only_ = new_global("__ftlx_std_only", long_type);
    ext().std_only_->referenced = ext().std_only_->written = true;
    ext().std_init_ = internal_func(interner().intern("__ftlx_std_init"), void_type, {});
    Func* init = global_init_func();
    Override in_f(fn_, ext().std_init_);
    auto set = [&](int v) { return expr_stmt(assign(var_ref(ext().std_only_, loc), int_lit(v, long_type)), loc); };
    ext().std_init_->body = block_of({set(1), expr_stmt(call(init, {}, loc), loc), set(0)}, loc);
    if (Ftlx::dyn.system) {  // (std::cout needs the stream)
        Vec<Stmt*>& list = ext().std_init_->body->list();
        list.insert(list.begin(), expr_stmt(call(ftlx_rt("__ftl_x_s_start"), {}, loc), loc));
    }
    return ext().std_init_;
}

// Runs after the start code is in its final order. Each module that has an inline variable initializes it at start: the first one does it for
// all. The library's variables
// come first, in every module: the loader calls ftlx_std_init (rt/dl.c), and so does the start code itself.
void PluginParser::ftlx_once_list(Vec<Stmt*>& from, bool tls) {
    SrcLoc loc{};
    UnorderedMap<Var*, Stmt*> done;
    Stmt* library = mk_stmt(StmtKind::Block, loc);
    Vec<Stmt*> list;
    for (Stmt* s : from) {
        if (contains(ext().touches_, s)) continue;
        Var* v = s && s->kind == StmtKind::Expr ? ftlx_target(s->expr) : nullptr;
        if (!v || !ext().once_.contains(v) || v->tls != tls) {
            list.push_back(s);
            continue;
        }
        if (Stmt* before = done[v]) {
            before->body->list().push_back(s);
            continue;
        }
        bool std = ext().std_vars_.contains(v) && ext().std_only_ && !tls;
        Var* d = new_global(String(interner().name(v->name)) + ".once", long_type);
        d->referenced = d->written = true;
        d->tls = tls;
        const String symbol = Plugin::itanium ? ftlx_gnu_symbol(v) : String();
        if (!symbol.empty()) ftlx_share(d, "_ZGV" + (symbol.starts_with("_Z") ? symbol.substr(2) : std::to_string(symbol.size()) + symbol));
        else if (String n; ftlx_put_var(v, n)) ftlx_share(d, ftlx_versioned(n + ".once"));
        Stmt* i = mk_stmt(StmtKind::If, loc);
        // G++ has one byte of it.
        i->expr = bin(ExprKind::Eq, int_type,
            symbol.empty() ? var_ref(d, loc) : bin(ExprKind::BitAnd, long_type, var_ref(d, loc), int_lit(255, long_type)), int_lit(0, long_type));
        // g++ may have made the object at compile time, in its own copy, and count only the destructor: then this copy has no table yet
        if (!symbol.empty() && v->ty->is_class() && v->ty->sd->polymorphic)
            i->expr = bin(ExprKind::LogOr, int_type, i->expr,
                bin(ExprKind::Eq, int_type, deref(cast(addr_of(var_ref(v, loc)), ptr(long_type)), loc), int_lit(0, long_type)));
        i->body = block_of({expr_stmt(assign(var_ref(d, loc), int_lit(1, long_type)), loc), s}, loc);
        done[v] = i;
        if (std && library->list().empty()) list.push_back(expr_stmt(call(ext().std_init_, {}, loc), loc));
        (std ? library->list() : list).push_back(i);
    }
    if (tls) {
        list.insert(list.begin() + !list.empty(), ext().touches_.begin(), ext().touches_.end());  // (after "flag = 1")
    } else if (ext().std_only_) {
        library->list().push_back(mk_stmt(StmtKind::Return, loc));
        Stmt* i = mk_stmt(StmtKind::If, loc);
        i->expr = bin(ExprKind::Ne, int_type, var_ref(ext().std_only_, loc), int_lit(0, long_type));
        i->body = library;
        list.insert(list.begin(), i);
    }
    from.assign(list.begin(), list.end());
}
void PluginParser::ftlx_init_once() {
    if (global_init_ && global_init_->body && (ext().std_only_ || !ext().once_.empty())) {
        Override in_init(fn_, global_init_);
        ftlx_once_list(global_init_->body->list(), false);
    }
    if (tls_lazy_ && tls_lazy_->body && (!ext().touches_.empty() || !ext().once_.empty())) {
        Override in_lazy(fn_, tls_lazy_);
        ftlx_once_list(tls_lazy_->body->list(), true);
    }
}

// Class tables: type_info, size, place of the word, number of slots, operator delete, destroying operator delete, slots,
// number of bases, then (its type, 2 * offset + 1 if not public, or -1 if ambiguous) of each.
enum : i64 { TabType, TabSize, TabPlace, TabSlots, TabDelete, TabDestroy, TabFirst };
enum : i64 { GnuTop = -2, GnuType = -1, GnuFirst = 2 };  // the same with -fabi=gnu (seen from the slots; the slots seen from the table's begin)

static Vec<Pair<Type*, u32>> ftlx_subobjects(Type* c) {
    Vec<Pair<Type*, u32>> out;
    auto walk = [&](auto& self, Type* t, u32 off) -> void {
        for (auto& [x, o] : out)
            if (x->sd == t->sd && o == off) return;
        out.push_back({t, off});
        for (const BaseSpec& b : t->sd->bases) {
            u32 o = off + b.offset;
            if (b.is_virtual)
                for (const VBase& v : c->sd->vbases)
                    if (v.ty->sd == b.ty->sd) o = v.offset;
            self(self, b.ty, o);
        }
    };
    walk(walk, c, 0);
    return out;
}

// The constant that stands for a type where files compare them: hash of the name, the name, 1 for a pointer. Two are the same
// type if they are the same constant or have the same name; a type no other file can name has none (rt/cxx.c).
Var* PluginParser::ftlx_type(Type* t) {
    t = Types::unqual(t);
    Var*& g = ext().type_vars_[type_key(t)];
    if (g) return g;
    g = new_global("__ftlx_type<" + type_key(t) + ">", array(long_type, 3));
    g->has_init = g->referenced = true;
    String n;
    const bool shared = ftlx_put_type(t, n);
    ftlx_data_words(g, {shared ? i64(fnv1a(n)) : 0, 0, i64(t->is_ptr() || t->mem_of)});
    if (shared) g->relocs().push_back({8, i32(str_literal(n, SrcLoc{})->ival)});
    return g;
}

Var* PluginParser::ftlx_table(Type* c, u32 word) {
    for (const FtlxTable& t : ext().tables_)
        if (t.c->sd == c->sd && t.word == word && t.node < 0) return t.g;
    Var* g = new_global("__ftlx_table<" + type_key(c) + ">+" + std::to_string(word), array(long_type, 1));
    g->has_init = g->referenced = true;
    ext().tables_.push_back({.c = c, .g = g, .word = word});
    return g;
}

Pair<Var*, i64> PluginParser::ftlx_word_table(Type* c, u32 word) {
    if (!Plugin::itanium) return {ftlx_table(c, word), 0};
    const FtlxGroup& t = ftlx_gnu_group(c);
    for (usize i = 0; i < t.parts.size(); ++i)
        if (t.parts[i].word == word) return {t.g, t.first[i]};
    fatal(SrcLoc{}, "internal: '{}' has no table for the word at {}", Types::display(c), word);
}

// The word an object of class c gets: its number while constants are evaluated, else the table's address.
Expr* PluginParser::ftlx_store_words(Type* c, Expr* obj) {
    SrcLoc loc{};
    if (Plugin::itanium && !c->sd->vbases.empty()) return ftlx_gnu_store(c, obj);
    auto word = [&](Expr* at, u32 k, Expr* table) {
        Expr* v = cond_of({long_type, call(rt("__builtin_is_constant_evaluated"), {}, loc), int_lit(word_class_id(c, k), long_type), table}, loc);
        return assign(at, v);
    };
    auto table = [&](u32 k) {
        auto [t, first] = ftlx_word_table(c, k);
        Expr* at = cast(addr_of(var_ref(t, loc)), long_type);
        return first ? bin(ExprKind::Add, long_type, at, int_lit(first, long_type)) : at;
    };
    u32 own = c->sd->cid_offset;
    Expr* r = word(member(obj, own, long_type), own, table(own));
    Vec<u32> offs;
    collect_cid_offsets(c, 0, offs);
    for (u32 o : offs)
        if (o != own) r = comma(r, word(member(obj, o, long_type), o, table(o)));
    for (const VBase& v : c->sd->vbases) {
        if (!v.ty->sd->polymorphic) continue;
        Vec<u32> at{v.ty->sd->cid_offset};
        collect_cid_offsets(v.ty, 0, at);
        for (u32 o : at) {
            Expr* place = bin(ExprKind::Sub, long_type, cast(addr_of(member(vbase_lvalue(obj, v), o, long_type)), long_type), cast(addr_of(obj), long_type));
            Expr* t = cast(call(ftlx_rt("__ftl_x_place"), {cast(table(v.offset + o), ptr(long_type)), place}, loc), long_type);
            r = comma(r, word(member(vbase_lvalue(obj, v), o, long_type), v.offset + o, t));
        }
    }
    return r;
}

Expr* PluginParser::ftlx_entry_of(Expr* table, i64 k) {
    return deref(cast(bin(ExprKind::Add, long_type, table, int_lit(8 * k, long_type)), ptr(long_type)), SrcLoc{});
}
// Where the whole object of the word at p + cid begins, seen from the word.
Expr* PluginParser::ftlx_place(Type* from, Var* p, SrcLoc loc) {
    return ftlx_entry_of(member(un(ExprKind::Deref, from, cast(var_node(p, p->ty, loc), ptr(from))), from->sd->cid_offset, long_type), TabPlace);
}

// The function a slot holds: impl itself, or one that adjusts 'this' or the result first.
Func* PluginParser::ftlx_slot(const FtlxTable& t, Func* f, FtlxOne* out) {
    u32 of = t.word - f->cls->sd->cid_offset, oi = 0;
    Func* impl = t.c->sd->poly_repeat ? subobject_overrider(t.c, of, f, &oi) : final_overrider(t.c, f);
    if (out) *out = {{t.c, impl, of, oi}};
    if (impl->is_pure) return ftlx_rt("__ftl_pure_virtual");
    if (!t.c->sd->poly_repeat) {
        of = 0;
        if (t.c->sd != f->cls->sd) is_base_of(f->cls, t.c, &of);
        if (t.c->sd != impl->cls->sd) is_base_of(impl->cls, t.c, &oi);
    }
    use(impl);
    const i64 delta = i64(oi) - i64(of);
    FtlxOne one{{t.c, impl, of, oi}, delta};
    if (out) *out = one;
    if (!delta && (same_type(impl->ty->base, f->ty->base) || (Plugin::itanium && !ftlx_gnu_moves(impl, f)))) return impl;
    return ftlx_adjuster("__ftlx_adjust<" + String(interner().name(t.g->name)) + "," + (Plugin::itanium ? std::to_string(t.word) + "," : "") +
                             String(interner().name(f->name)) + "," + std::to_string(f->vslot) + ">",
        f, one);
}
Func* PluginParser::ftlx_adjuster(const String& name, Func* f, const FtlxOne& one) {
    Func* d = arena().make<Func>();
    *d = *dispatcher_of(f);
    d->name = interner().intern(name);
    d->body = nullptr;
    d->params.clear(), d->locals.clear();
    for (Var* p : dispatcher_of(f)->params) d->params.push_back(new_var(p->name, p->ty));
    d->locals = d->params;
    if (d->va) d->va = d->params.back();
    prog_.funcs.push_back(d);
    Plugin::overrider = &one;
    build_dispatcher(f, d);
    Plugin::overrider = nullptr;
    use(d);
    return d;
}

void PluginParser::ftlx_data_words(Var* g, const Vec<FtlxWord>& w) {
    g->ty = array(long_type, i64(w.size()));
    g->data().assign(w.size() * 8, 0);
    g->relocs().clear();  // (the frame table is filled again when more functions have come)
    for (usize i = 0; i < w.size(); ++i)
        if (w[i].g) g->relocs().push_back({u32(8 * i), -1, w[i].g, 0});
        else if (w[i].f) ftlx_put_fn(g, u32(8 * i), func_id(w[i].f, ftlx_id_type(w[i].f)));
        else std::memcpy(g->data().data() + 8 * i, &w[i].v, 8);
}
void PluginParser::ftlx_put_typeid(Var* g, u32 at, Type* t) {
    if (const Entry* e = std_entry(interner().intern("type_info")); e && e->kind == EntryKind::Type && static_cast<Type*>(e->p)->sd->complete) {
        Var* v = Plugin::itanium ? ftlx_gnu_type_info(t) : typeid_object(t, SrcLoc{})->var;
        v->referenced = true;
        g->relocs().push_back({at, -1, v, Plugin::itanium && !Plugin::other_std ? 8 : 0});
    }
}

Func* PluginParser::ftlx_own_delete(Type* c, bool destroying) {
    SrcLoc loc{};
    static const u32 sym = interner().intern("operator delete");
    Type* tag = nullptr;
    Func* dd = destroying_delete_of(c, &tag);
    Vec<Func*> own;
    collect_methods(c, sym, own);
    if (destroying ? !dd : dd || (own.empty() && c->align <= 16)) return nullptr;
    Func* f = internal_func(interner().intern(String(destroying ? "__ftlx_destroy<" : "__ftlx_delete<") + type_key(c) + ">"), void_type,
                            {ptr(void_type), ulong_type});
    Override in_f(fn_, f);
    f->locals.resize(f->params.size());
    Expr* top = var_ref(f->params[0], loc);
    Expr* e;
    if (destroying) {
        Expr* obj = cast(top, ptr(c));
        Type* want = dd->ty->params[0];
        if (want->is_ptr() && want->base->is_struct() && want->base->sd != c->sd) obj = upcast(obj, want->base);
        e = destroying_call(dd, tag, c, obj, loc);
    } else {
        e = class_release(c, top, var_ref(f->params[1], loc), false, false, loc);
    }
    f->body = block_of({expr_stmt(cast(e, void_type), loc)}, loc);
    return f;
}

void PluginParser::ftlx_fill_table(FtlxTable t) {
    if (t.node >= 0) return ftlx_data_words(t.g, ftlx_gnu_words_virtual(t));
    Vec<Pair<Type*, u32>> subs = ftlx_subobjects(t.c);
    Type* own = nullptr;  // the outermost class whose word this is
    u32 at = 0;
    for (auto& [b, off] : subs)
        if (b->sd->polymorphic && off + b->sd->cid_offset == t.word) {
            own = b, at = off;
            break;
        }
    if (!own) fatal(SrcLoc{}, "internal: class table of '{}'", Types::display(t.c));
    Vec<Func*> fs(own->sd->vtable.begin(), own->sd->vtable.end());
    Vec<FtlxWord> w{0, i64(t.c->size), i64(t.word), i64(fs.size()), ftlx_own_delete(t.c, false), ftlx_own_delete(t.c, true)};
    for (Func* f : fs) w.push_back(ftlx_slot(t, f));
    usize count = w.size();
    w.push_back(0);
    Vec<StructDef*> seen;
    for (auto& [b, off] : subs) {
        if (contains(seen, b->sd)) continue;
        seen.push_back(b->sd);
        i64 v = 2 * i64(off) + (b->sd != t.c->sd && !public_base(b, t.c));
        if (b->sd != t.c->sd && base_subobjects(b, t.c) > 1) {
            u32 o = 0;
            v = t.c->sd->poly_repeat && subobject_downcast(t.c, own, at, b, &o) ? 2 * i64(o) : -1;
        }
        ++w[count].v, w.push_back(ftlx_type(b)), w.push_back(v);
    }
    ftlx_data_words(t.g, w);
    ftlx_put_typeid(t.g, 0, t.c);
}

// Exceptions.
// The C runtime throws only what a function it was given throws. (With real pointers every indirect call may: through abort
// and the signal handlers that would be all of it, free too.)
bool PluginParser::ftlx_may_raise(const Func* f) {
    if (!f->c_runtime || interner().name(f->name).starts_with("__ftl_co")) return true;
    return any_of(f->ty->params, [](const Type* t) {
        while (t->is_ptr() && t->base->is_ptr()) t = t->base;  // (a coroutine's frame starts with a function's address)
        return t->is_ptr() && t->base->kind == TypeKind::Func;
    });
}
Expr* PluginParser::ftlx_exc_alloc(Var* p, Type* t, SrcLoc loc) {
    if (Plugin::other_std) return ftlx_gnu_exc_alloc(p, t, loc);
    ext().marking_ = true;
    Expr* a = exc_alloc(p, t, loc);
    ext().marking_ = false;
    Var* g = nullptr;
    String name = "__ftlx_thrown<" + type_key(t) + ">";
    for (const FtlxThrown& x : ext().thrown_)
        if (same_type(x.t, t)) g = x.g;
    if (!g) {
        g = new_global(name, array(long_type, 1));
        g->has_init = g->referenced = true;
        ext().thrown_.push_back({t, g});
    }
    Expr* at = bin(ExprKind::Sub, long_type, cast(var_ref(p, loc), long_type), int_lit(8, long_type));
    return comma(a, assign(deref(cast(at, ptr(long_type)), loc), cast(addr_of(var_ref(g, loc)), long_type)));
}
// Upstream's number of the type thrown: the same in every file. The code asks it only for these two, else the record.
int PluginParser::ftlx_exc_number(int id) {
    if (!Plugin::class_tables) return id;
    static const u32 cancel = interner().intern("__ftl_co_cancel_t");
    Type* t = exc_types_[usize(id) - 1];
    return t->nullp ? 2 : t->is_struct() && !t->sd->user_class && !t->sd->tmpl && t->sd->name == cancel ? 3 : 1;
}

void PluginParser::ftlx_fill_thrown(FtlxThrown x) {
    SrcLoc loc{};
    Type* t = x.t;
    Func* drop = nullptr;
    if (t->is_owning() || (t->is_struct() && full_dtor(t))) {
        Func* f = internal_func(interner().intern("__ftlx_drop<" + type_key(t) + ">"), void_type, {ptr(void_type)});
        Override in_f(fn_, f);
        Override no_check(no_exc_check_, true);
        f->locals.resize(f->params.size());
        f->body = block_of({expr_stmt(destroy_any(deref(cast(var_ref(f->params[0], loc), ptr(t)), loc)), loc)}, loc);
        drop = f;
    }
    Vec<FtlxWord> w{ftlx_type(t), drop, i64(t->align > 16 ? t->align : 16), i64(t->is_ptr() && t->nullp), 0, 0, 0};
    auto add = [&](Type* c, i64 code) { ++w[6].v, w.push_back(ftlx_type(c)), w.push_back(code); };
    // A pointer is also caught by one to a more qualified type.
    auto pointers = [&](Type* to, u8 cv, i64 code) {
        for (u8 q = 0; q < 4; ++q)
            if ((q & cv) == cv) add(ptr(q ? Types::qual(to, q) : to), code);
    };
    if (t->is_struct()) {
        for (auto& [b, off] : ftlx_subobjects(t))
            if (b->sd != t->sd && catchable_base(b, t)) add(b, i64(off) + 1);
    } else if (t->is_ptr() && !t->nullp && !t->mem_of && t->base) {
        Type* to = Types::unqual(t->base);
        u8 cv = Types::pointee_cv(t) & 3;
        pointers(to, cv, 1);
        if (to->kind != TypeKind::Func) pointers(void_type, cv, 1);
        else if (to->nx) {
            Type* plain = arena().make<Type>(*to);
            plain->nx = false, plain->ptr_cache = nullptr;
            pointers(plain, 0, 1);
        }
        if (to->is_struct() && to->sd->complete)
            for (auto& [b, off] : ftlx_subobjects(to)) {
                if (b->sd == to->sd || !catchable_base(b, to)) continue;
                i64 code = i64(off) + 1;
                u32 inner = 0;
                if (const VBase* v = vbase_path(b, to, &inner)) code = -1 - (i64(inner) << 32 | v->ptr_offset);
                pointers(b, cv, code);
            }
    }
    ftlx_data_words(x.g, w);
    ftlx_put_typeid(x.g, 32, t);
    x.g->relocs().push_back({40, i32(str_literal(exc_type_name(t), loc)->ival)});
}

// What makes a thread's objects (rt/dl.c) is called wherever the first of them is used, also in a destructor while an exception is on its way.
// The constructors must not see that exception: a function that looks at the flag takes it to be clear when it is entered. An exception of
// their own ends the program, as C++ has it. Nothing is thrown out of this function, so its callers don't look: ftlx_may_raise.
void PluginParser::ftlx_exc_aside() {
    Func* f = runtime_func("__ftl_x_tls_make");
    if (!f || !f->referenced) return;
    SrcLoc loc{};
    ext().aside_ = f;
    f->is_noexcept = f->strict_noexcept = true, f->lazy = nullptr;
    f->params.clear();
    f->params.push_back(new_var(0, f->ty->params[0]));
    f->locals = f->params;
    Override in(fn_, f);
    Override no_check(no_exc_check_, true);
    Vec<Stmt*> list;
    auto add = [&](Expr* e) { list.push_back(expr_stmt(e, loc)); };
    Vec<Pair<Var*, Var*>> kept;
    for (Var* v : {exc_active_, exc_obj_, exc_type_}) {
        kept.push_back({v, new_temp(v->ty, loc)});
        add(assign(var_ref(kept.back().second, loc), var_ref(v, loc)));
    }
    auto parked = [&](ExprKind by) { add(assign(var_ref(exc_parked_, loc), bin(by, int_type, var_ref(exc_parked_, loc), var_ref(kept[0].second, loc)))); };
    parked(ExprKind::Add);
    add(assign(var_ref(exc_active_, loc), int_lit(0, int_type)));
    add(call(ftlx_rt("__ftl_x_tls_run"), {var_ref(f->params[0], loc)}, loc));
    if (prog_.uncaught) add(when(bin(ExprKind::Ne, int_type, var_ref(exc_active_, loc), int_lit(0, int_type)), call(prog_.uncaught, {}, loc), loc));
    parked(ExprKind::Sub);
    for (auto [v, was] : kept) add(assign(var_ref(v, loc), var_ref(was, loc)));
    f->body = block_of({}, loc);
    f->body->list().assign(list.begin(), list.end());
}

// Called where upstream has built its functions over all exception types: these look at the record instead.
void PluginParser::ftlx_exc_finish() {
    if (!Plugin::class_tables) return;
    SrcLoc loc{};
    catch_all_ = true;  // (another file may have a handler)
    prog_.has_handlers = true;
    if (Plugin::other_std) return ftlx_gnu_exc_finish();
    if (!ext().caught_) ext().caught_ = new_global("__ftlx_caught", array(long_type, 1));
    Vec<FtlxWord> w{0};
    for (Type* t : exc_types_) w.push_back(ftlx_type(t));
    ftlx_data_words(ext().caught_, w);
    ext().caught_->has_init = ext().caught_->referenced = true;
    {
        Override in(fn_, exc_isa_);
        Expr* type = index(var_ref(ext().caught_, loc), var_ref(exc_isa_->params[1], loc), loc);
        exc_isa_->body = block_of({return_of(call(ftlx_rt("__ftl_x_isa"), {var_ref(exc_obj_, loc), cast(type, ptr(long_type))}, loc), loc)}, loc);
    }
    {
        Override in(fn_, exc_free_);
        exc_free_->body = block_of({expr_stmt(call(ftlx_rt("__ftl_x_exc_free"), {cast(var_ref(exc_free_->params[0], loc), ptr(void_type))}, loc), loc)}, loc);
    }
    ftlx_exc_outside();
}
// What functions of other files may do with exceptions.
void PluginParser::ftlx_exc_outside() {
    for (auto& [f, name] : ext().imports)
        if (!f->is_noexcept && ftlx_may_raise(f)) const_cast<Func*>(f)->may_throw = true;
        else if (Plugin::other_std && !f->c_runtime) const_cast<Func*>(f)->exc_checks = true;  // (g++'s may call this program's, which take the flag to be clear)
    ftlx_exc_aside();
    drain_lazy();
}
void PluginParser::ftlx_exc_current() {
    SrcLoc loc{};
    auto info = [&](Var* obj, int k) { return call(ftlx_rt("__ftl_x_exc_info"), {var_ref(obj, loc), int_lit(k, int_type)}, loc); };
    if (const Entry* e = std_entry(interner().intern("__ftl_exc_type_info")); e && e->kind == EntryKind::Func)
        if (Func* f = static_cast<Func*>(e->p); f->referenced && !f->body && exc_active_ && !Plugin::other_std) {
            Override in(fn_, f);
            f->body = block_of({return_of(cast(info(exc_hobj_, 4), f->ty->base), loc)}, loc);
        }
    const Entry* e = hook_entry(HookId::lib_exc_current);
    if (!e || e->kind != EntryKind::Func) return;
    Func* f = static_cast<Func*>(e->p);
    if (f->body || f->ty->params.size() != 1) return;
    f->params.clear();
    f->params.push_back(new_var(0, f->ty->params[0]));
    f->locals = f->params;
    Override in(fn_, f);
    Override no_check(no_exc_check_, true);
    Stmt* body = mk_stmt(StmtKind::Block, loc);
    if (!exc_active_ || Plugin::other_std) {
        f->body = block_of({return_of(cast(int_lit(0, long_type), f->ty->base), loc)}, loc);
        return;
    }
    const Entry* we = hook_entry(HookId::lib_exc_what);
    if (Type* xt = we && we->kind == EntryKind::Func ? static_cast<Func*>(we->p)->ty->params[0]->base : nullptr) {
        Var* k = new_temp(long_type, loc);
        body->list().push_back(
            expr_stmt(assign(var_ref(k, loc),
                          call(ftlx_rt("__ftl_x_isa"), {var_ref(exc_obj_, loc), cast(addr_of(var_ref(ftlx_type(xt), loc)), ptr(long_type))}, loc)),
                loc));
        Stmt* s = mk_stmt(StmtKind::If, loc);
        s->expr = bin(ExprKind::Ne, int_type, var_ref(k, loc), int_lit(0, long_type));
        Expr* at = bin(ExprKind::Add, long_type, cast(var_ref(exc_obj_, loc), long_type),
                       bin(ExprKind::Sub, long_type, cast(var_ref(k, loc), long_type), int_lit(1, long_type)));
        s->body = expr_stmt(assign(deref(var_ref(f->params[0], loc), loc), lib_call(HookId::lib_exc_what, {cast(at, ptr(xt))}, loc)), loc);
        body->list().push_back(s);
    }
    body->list().push_back(return_of(cast(info(exc_obj_, 5), f->ty->base), loc));
    f->body = body;
    drain_lazy();
}

// std::function: the number becomes the address of {manage, call, number}, with the sign bit and upstream's heap bit. Upstream's
// two functions, which switch over the numbers of this file, start with a call through the record.
Expr* PluginParser::ftlx_callable(Type* cls, Type* fty, i64 number) {
    SrcLoc loc{};
    String name = "__ftlx_callable<" + std::to_string(number) + "," + wrap_key(fty) + ">";
    Var*& g = ext().callables_[name];
    if (!g) {
        g = new_global(name, array(long_type, 3));
        g->has_init = g->referenced = true;
        const Entry* e = hook_entry(HookId::rt_callable_manage);
        if (!e) lib_call("__ftl_callable_manage", {int_lit(0, long_type), int_lit(0, ptr(void_type), loc), int_lit(1, int_type)}, loc);
        e = hook_entry(HookId::rt_callable_manage);
        ext().new_callables_.push_back({g, static_cast<Func*>(e->p), dispatcher_for(fty, true), number});
    }
    return bin(ExprKind::Add, long_type, cast(addr_of(var_ref(g, loc)), long_type), int_lit(INT64_MIN | (number & 1), long_type));
}
void PluginParser::ftlx_callable_entry(Func* d, Stmt* body, usize entry) {
    SrcLoc loc{};
    Vec<Type*> ps(d->ty->params.begin(), d->ty->params.end());
    ps.push_back(long_type);
    Func* h = internal_func(interner().intern("__ftlx_via<" + String(interner().name(d->name)) + ">"), d->ty->base, ps);
    h->hidden = d->hidden, h->is_noexcept = d->is_noexcept;
    if (d->hidden) h->params[0]->name = sym_ret_;
    ftlx_call_address(h, d->ty, d->ty->params.size(), nullptr);
    Override in_d(fn_, d);
    Var* id = d->params[d->hidden];
    Expr* rec = bin(ExprKind::BitAnd, long_type, var_node(id, long_type, loc), int_lit(~(INT64_MIN | 1), long_type));
    Expr* c = mk(ExprKind::Call, d->ty->base->is_aggregate() ? void_type : d->ty->base, loc);
    c->fn = h;
    use(h);
    for (Var* p : d->params) c->args().push_back(p == id ? ftlx_entry_of(rec, 2) : var_node(p, p->ty, loc));
    c->args().push_back(ftlx_entry_of(rec, i64(entry)));
    Stmt* r = mk_stmt(StmtKind::Return, loc);
    Stmt* arm = mk_stmt(StmtKind::Block, loc);
    if (c->ty->kind == TypeKind::Void) arm->list().push_back(expr_stmt(c, loc));
    else r->expr = c;
    arm->list().push_back(r);
    // (made in this module: no need to leave it)
    Stmt* other = mk_stmt(StmtKind::If, loc);
    other->expr = bin(ExprKind::Ne, int_type, ftlx_entry_of(rec, i64(entry)), ftlx_fn_word(d));
    other->body = arm;
    arm = block_of({other, expr_stmt(assign(var_node(id, long_type, loc), ftlx_entry_of(rec, 2)), loc)}, loc);
    Stmt* s = mk_stmt(StmtKind::If, loc);
    s->expr = bin(ExprKind::Lt, int_type, var_node(id, long_type, loc), int_lit(-(i64{1} << 40), long_type));
    s->body = arm;
    body->list().insert(body->list().begin(), s);
}

// h's body: a call of the function at target (default: h's last parameter) with h's first n parameters.
void PluginParser::ftlx_call_address(Func* h, Type* fty, usize n, Expr* target) {
    if (!target) target = var_ref(h->params.back(), SrcLoc{});
    ext().quiet_ = h->is_noexcept;
    if (ftlx_marshalled(fty, 0)) ftlx_marshal_call(h, fty, fty->base->is_aggregate(), n, target);
    else ftlx_direct_call(h, fty, 0, n, target);
    ext().quiet_ = false;
}

// In place of upstream's finish_polymorphism: every function that switched over class numbers reads the table.
void PluginParser::ftlx_finish_polymorphism() {
    SrcLoc loc{};
    auto returns = [&](Func* f, Expr* r) { f->body = block_of({return_of(r, loc)}, loc); };
    while (ext().filled_ < ext().tables_.size() || ftlx_gnu_fill_next())
        if (ext().filled_ < ext().tables_.size()) ftlx_fill_table(ext().tables_[ext().filled_++]);
    for (; ext().thrown_filled_ < ext().thrown_.size(); ++ext().thrown_filled_) ftlx_fill_thrown(ext().thrown_[ext().thrown_filled_]);
    for (; ext().callables_filled_ < ext().new_callables_.size(); ++ext().callables_filled_) {
        FtlxCallable c = ext().new_callables_[ext().callables_filled_];
        ftlx_data_words(c.g, {c.manage, c.call, -c.number});
    }
    for (usize i = 0; i < dynamic_cast_offsets_.size(); ++i) {
        DynamicCastOffset d = dynamic_cast_offsets_[i];
        if (d.f->body) continue;
        Override in_f(fn_, d.f);
        if (Plugin::itanium) {
            d.f->locals.resize(d.f->params.size());
            if (d.target) returns(d.f, ftlx_gnu_cast(d.from, d.target, d.f->params[1]));
            else returns(d.f, bin(ExprKind::Add, long_type, ftlx_entry_of(var_ref(d.f->params[0], loc), GnuTop), int_lit(d.from->sd->cid_offset, long_type)));
            continue;
        }
        bool down = d.target && d.from->sd != d.target->sd && is_base_of(d.from, d.target, nullptr) && public_base(d.from, d.target);
        returns(d.f, call(ftlx_rt("__ftl_x_dcast"),
                         {cast(var_ref(d.f->params[0], loc), ptr(long_type)),
                             d.target ? cast(addr_of(var_ref(ftlx_type(d.target), loc)), ptr(long_type)) : int_lit(0, ptr(long_type), loc),
                             int_lit(d.from->sd->cid_offset, long_type), int_lit(down, int_type)},
                         loc));
    }
    for (auto& [t, f] : dsize_funcs_)
        if (!f->body) {
            Override in_f(fn_, f);
            // G++: ::delete gets the static size.
            returns(f, Plugin::itanium ? int_lit(t->size, ulong_type) : cast(ftlx_entry_of(var_ref(f->params[0], loc), TabSize), ulong_type));
        }
    for (int destroying = 0; destroying < 2; ++destroying)
        for (auto& [t, f] : destroying ? ddel_funcs_ : mdel_funcs_) {
            if (f->body) continue;
            if (Plugin::itanium) {  // (only for ::delete: ftlx_gnu_delete)
                Override in_f(fn_, f);
                returns(f, int_lit(0, int_type));
                continue;
            }
            if (!ext().release_) {
                ext().release_ = internal_func(interner().intern("__ftlx_release"), void_type, {ptr(void_type), ulong_type, long_type});
                ftlx_call_address(ext().release_, func(void_type, {ptr(void_type), ulong_type}, false), 2, nullptr);
            }
            Override in_f(fn_, f);
            f->locals.resize(f->params.size());
            auto own = [&] { return ftlx_entry_of(var_ref(f->params[0], loc), destroying ? TabDestroy : TabDelete); };
            Expr* c = call(ext().release_, {var_ref(f->params[1], loc), destroying ? int_lit(0, ulong_type) : var_ref(f->params[2], loc), own()}, loc);
            returns(f,
                cond_of({int_type, bin(ExprKind::Ne, int_type, own(), int_lit(0, long_type)), comma(c, int_lit(1, int_type)), int_lit(0, int_type)},
                    loc));
        }
    if (dyn_typeid_ && !dyn_typeid_->body) {
        Override in_f(fn_, dyn_typeid_);
        Expr* info = ftlx_entry_of(var_ref(dyn_typeid_->params[0], loc), Plugin::itanium ? i64(GnuType) : i64(TabType));
        if (Plugin::itanium && !Plugin::other_std) info = bin(ExprKind::Add, long_type, info, int_lit(8, long_type));  // (ftlx_gnu_typeid)
        returns(dyn_typeid_, cast(info, dyn_typeid_->ty->base));
    }
    for (; dispatch_checked_ < dispatch_order_.size(); ++dispatch_checked_) {
        Func* f = dispatch_order_[dispatch_checked_];
        Func* d = dispatchers_[f];
        Override in_d(fn_, d);
        Var* self = d->params[f->hidden - 1];
        Expr* table = member(un(ExprKind::Deref, f->cls, var_node(self, self->ty, loc)), f->cls->sd->cid_offset, long_type);
        d->attrs &= u16(~(FnAttr::Pure | FnAttr::Const));
        ftlx_call_address(d, d->ty, d->params.size(), ftlx_entry_of(table, Plugin::itanium ? ftlx_gnu_slot(f) : TabFirst + f->vslot));
    }
    // Objects made at compile time need the tables of their classes.
    for (; ext().scanned_ < prog_.globals.size(); ++ext().scanned_) ftlx_image(prog_.globals[ext().scanned_], false);
}

// The class numbers in constant data. write: they become the tables' addresses.
bool PluginParser::ftlx_image(Var* g, bool write) {
    if (!g || !g->global || !g->ty || g->cdata().empty()) return false;
    bool found = false;
    auto class_words = [&](Type* c, usize at) {
        Vec<u32> offs{c->sd->cid_offset};
        collect_cid_offsets(c, 0, offs);
        for (const VBase& v : c->sd->vbases)
            if (v.ty->sd->polymorphic) {
                Vec<u32> in{v.ty->sd->cid_offset};
                collect_cid_offsets(v.ty, 0, in);
                for (u32 o : in) offs.push_back(v.offset + o);
            }
        for (u32 o : offs) {
            i32 id = 0;
            if (at + o + 8 > g->cdata().size()) continue;
            std::memcpy(&id, g->cdata().data() + at + o, 4);
            if (id == 0) continue;
            found = true;
            auto [t, first] = ftlx_word_table(c, o);
            if (!write) continue;
            std::memset(g->data().data() + at + o, 0, 8);
            g->relocs().push_back({u32(at + o), -1, t, first});
        }
    };
    auto walk = [&](auto& self, Type* t, usize at, bool whole) -> void {
        t = Types::unqual(t);
        if (t->kind == TypeKind::Array && t->base && t->count > 0 && t->base->size && ftlx_has_words(t->base)) {
            for (i64 k = 0; k < t->count; ++k) self(self, t->base, at + usize(k) * t->base->size, true);
            return;
        }
        if (!t->is_struct() || !ftlx_has_words(t)) return;
        if (whole && t->sd->polymorphic) class_words(t, at);
        for (const BaseSpec& b : t->sd->bases)
            if (!b.is_virtual) self(self, b.ty, at + b.offset, false);
        for (const Field& f : t->sd->fields)
            if (!f.variant && f.ty) self(self, f.ty, at + f.offset, true);
    };
    walk(walk, g->ty, 0, true);
    return found;
}

// The last step of the front end.
void PluginParser::ftlx_finish() {
    if (!Plugin::class_tables) return;
    for (usize i = 0; i < prog_.globals.size(); ++i) ftlx_image(prog_.globals[i], true);
    for (usize i = 0; Plugin::itanium && i < prog_.globals.size(); ++i) ftlx_gnu_image(prog_.globals[i]);
}

}
}
