// A table for each class, whose address its objects hold.
namespace Ftl {
namespace {

// Class tables: type_info, size, place of the word, number of slots, operator delete, destroying operator delete,
// slots, number of bases, then (its type, 2 * offset + 1 if not public, or -1 if ambiguous) of each. Objects hold the
// address of the slots, as with other compilers: Windows' COM interfaces are no more than that.
enum : i64 { TabType = -6, TabSize, TabPlace, TabSlots, TabDelete, TabDestroy, TabFirst };
enum : i64 {
    GnuTop = -2,
    GnuType = -1,
    GnuFirst = 2
};  // the same with -fabi=gnu (seen from the slots; the slots seen from the table's begin)

static Vec<Pair<Type*, u32>> subobjects(Type* c) {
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

// The constant that stands for a type where files compare them: hash of the name, the name, 1 for a pointer. Two are
// the same type if they are the same constant or have the same name; a type no other file can name has none (rt/cxx.c).
Var* PluginParser::type_record(Type* t) {
    t = Types::unqual(t);
    Var*& g = ext().type_vars_[type_key(t)];
    if (g) return g;
    g = new_global("__ftlx_type<" + type_key(t) + ">", array(long_type, 3));
    g->has_init = g->referenced = true;
    String n;
    const bool shared = put_type(t, n);
    data_words(g, {shared ? i64(fnv1a(n)) : 0, 0, i64(t->is_ptr() || t->mem_of)});
    if (shared) g->relocs().push_back({8, i32(str_literal(n, SrcLoc{})->ival)});
    return g;
}

Var* PluginParser::class_table(Type* c, u32 word) {
    for (const ClassTable& t : ext().tables_)
        if (t.c->sd == c->sd && t.word == word && t.node < 0) return t.g;
    Var* g = new_global("__ftlx_table<" + type_key(c) + ">+" + std::to_string(word), array(long_type, 1));
    g->has_init = g->referenced = true;
    ext().tables_.push_back({.c = c, .g = g, .word = word});
    return g;
}

Pair<Var*, i64> PluginParser::word_table(Type* c, u32 word) {
    if (!Ftlx::itanium) return {class_table(c, word), -8 * TabType};
    const TableGroup& t = gnu_group(c);
    for (usize i = 0; i < t.parts.size(); ++i)
        if (t.parts[i].word == word) return {t.g, t.first[i]};
    fatal(SrcLoc{}, "internal: '{}' has no table for the word at {}", Types::display(c), word);
}

// The word an object of class c gets: its number while constants are evaluated, else the table's address.
Expr* PluginParser::store_words(Type* c, Expr* obj) {
    SrcLoc loc{};
    if (Ftlx::itanium && !c->sd->vbases.empty()) return gnu_store(c, obj);
    auto word = [&](Expr* at, u32 k, Expr* table) {
        Expr* v = cond_of({long_type, call(rt("__builtin_is_constant_evaluated"), {}, loc),
                              int_lit(word_class_id(c, k), long_type), table},
            loc);
        return assign(at, v);
    };
    auto table = [&](u32 k) {
        auto [t, first] = word_table(c, k);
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
            Expr* place = bin(ExprKind::Sub, long_type,
                cast(addr_of(member(vbase_lvalue(obj, v), o, long_type)), long_type), cast(addr_of(obj), long_type));
            Expr* t = cast(
                call(rt_func("__ftl_x_place"), {cast(table(v.offset + o), ptr(long_type)), place}, loc), long_type);
            r = comma(r, word(member(vbase_lvalue(obj, v), o, long_type), v.offset + o, t));
        }
    }
    return r;
}

Expr* PluginParser::entry_of(Expr* table, i64 k) {
    return deref(cast(bin(ExprKind::Add, long_type, table, int_lit(8 * k, long_type)), ptr(long_type)), SrcLoc{});
}
// A virtual function with '...': only the call knows the types of its arguments, so it reads the class's table itself.
Expr* PluginParser::call_variadic_virtual(Func* f, Vec<Expr*>& args, SrcLoc loc) {
    if (Ftlx::arm64 && !Ftlx::dyn.none && shares_long_double(f->ty)) refuse_long_double(loc, interner().name(f->name));
    const bool by_ref = f->ty->params[f->hidden - 1]->kind == TypeKind::Ref;
    Var* self = new_temp(ptr(f->cls), loc);
    Expr* set = assign(var_ref(self, loc), cast(by_ref ? addr_of(args[0]) : args[0], ptr(f->cls)));
    auto object = [&] { return un(ExprKind::Deref, f->cls, var_ref(self, loc)); };
    args[0] = by_ref ? object() : cast(var_ref(self, loc), f->ty->params[f->hidden - 1]);
    const i64 slot = Ftlx::itanium ? gnu_slot(f) : TabFirst + f->vslot;
    Expr* at = comma(set, entry_of(member(object(), f->cls->sd->cid_offset, long_type), slot));
    Override method(virtual_target_, at);
    return call_through_pointer(at, outside_type(f), args, loc);
}
// Where the whole object of the word at p + cid begins, seen from the word.
Expr* PluginParser::whole_object(Type* from, Var* p, SrcLoc loc) {
    return entry_of(
        member(un(ExprKind::Deref, from, cast(var_node(p, p->ty, loc), ptr(from))), from->sd->cid_offset, long_type),
        TabPlace);
}

// The function a slot holds: impl itself, or one that adjusts 'this' or the result first.
Func* PluginParser::slot_target(const ClassTable& t, Func* f, SlotTarget* out) {
    u32 of = t.word - f->cls->sd->cid_offset, oi = 0;
    Func* impl = t.c->sd->poly_repeat ? subobject_overrider(t.c, of, f, &oi) : final_overrider(t.c, f);
    if (out) *out = {{t.c, impl, of, oi}};
    if (impl->is_pure) return rt_func("__ftl_pure_virtual");
    if (!t.c->sd->poly_repeat) {
        of = 0;
        if (t.c->sd != f->cls->sd) is_base_of(f->cls, t.c, &of);
        if (t.c->sd != impl->cls->sd) is_base_of(impl->cls, t.c, &oi);
    }
    use(impl);
    const i64 delta = i64(oi) - i64(of);
    SlotTarget one{{t.c, impl, of, oi}, delta};
    if (out) *out = one;
    const bool this_first = Ftlx::windows && f->ty->base->is_aggregate();  // (an entry for the table alone)
    if (!delta && !this_first && (same_type(impl->ty->base, f->ty->base) || (Ftlx::itanium && !gnu_moves(impl, f)))) return impl;
    Func* d = adjuster("__ftlx_adjust<" + String(interner().name(t.g->name)) + ","
            + (Ftlx::itanium ? std::to_string(t.word) + "," : "") + String(interner().name(f->name)) + ","
            + std::to_string(f->vslot) + ">",
        f, one);
    if (this_first) ext().this_first_.insert(d);
    return d;
}
Func* PluginParser::adjuster(const String& name, Func* f, const SlotTarget& one) {
    Func* d = arena().make<Func>();
    *d = *dispatcher_of(f);
    d->name = interner().intern(name);
    d->body = nullptr;
    d->params.clear(), d->locals.clear();
    for (Var* p : dispatcher_of(f)->params) d->params.push_back(new_var(p->name, p->ty));
    d->locals = d->params;
    if (d->va) d->va = d->params.back();
    prog_.funcs.push_back(d);
    Plugin::classes.overrider = &one;
    build_dispatcher(f, d);
    Plugin::classes.overrider = nullptr;
    use(d);
    return d;
}

void PluginParser::data_words(Var* g, const Vec<TableWord>& w) {
    g->ty = array(long_type, i64(w.size()));
    g->data().assign(w.size() * 8, 0);
    g->relocs().clear();  // (the frame table is filled again when more functions have come)
    for (usize i = 0; i < w.size(); ++i)
        if (w[i].g) g->relocs().push_back({u32(8 * i), -1, w[i].g, 0});
        else if (w[i].f) put_fn(g, u32(8 * i), func_id(w[i].f, id_type(w[i].f)));
        else std::memcpy(g->data().data() + 8 * i, &w[i].v, 8);
}
void PluginParser::put_typeid(Var* g, u32 at, Type* t) {
    if (const Entry* e = std_entry(interner().intern("type_info"));
        e && e->kind == EntryKind::Type && static_cast<Type*>(e->p)->sd->complete) {
        Var* v = Ftlx::itanium ? gnu_type_info(t) : typeid_object(t, SrcLoc{})->var;
        v->referenced = true;
        g->relocs().push_back({at, -1, v, Ftlx::itanium && !Ftlx::other_std ? 8 : 0});
    }
}

Func* PluginParser::own_delete(Type* c, bool destroying) {
    SrcLoc loc{};
    static const u32 sym = interner().intern("operator delete");
    Type* tag = nullptr;
    Func* dd = destroying_delete_of(c, &tag);
    Vec<Func*> own;
    collect_methods(c, sym, own);
    if (destroying ? !dd : dd || (own.empty() && c->align <= 16)) return nullptr;
    Func* f =
        internal_func(interner().intern(String(destroying ? "__ftlx_destroy<" : "__ftlx_delete<") + type_key(c) + ">"),
            void_type, {ptr(void_type), ulong_type});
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

void PluginParser::fill_table(ClassTable t) {
    if (t.node >= 0) return data_words(t.g, gnu_words_virtual(t));
    Vec<Pair<Type*, u32>> subs = subobjects(t.c);
    Type* own = nullptr;  // the outermost class whose word this is
    u32 at = 0;
    for (auto& [b, off] : subs)
        if (b->sd->polymorphic && off + b->sd->cid_offset == t.word) {
            own = b, at = off;
            break;
        }
    if (!own) fatal(SrcLoc{}, "internal: class table of '{}'", Types::display(t.c));
    Vec<Func*> fs(own->sd->vtable.begin(), own->sd->vtable.end());
    Vec<TableWord> w{0, i64(t.c->size), i64(t.word), i64(fs.size()), own_delete(t.c, false), own_delete(t.c, true)};
    for (Func* f : fs) w.push_back(slot_target(t, f));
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
        ++w[count].v, w.push_back(type_record(b)), w.push_back(v);
    }
    data_words(t.g, w);
    put_typeid(t.g, 0, t.c);
}

}
}
