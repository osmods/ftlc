// g++'s tables of classes: virtual bases, thunks, VTTs, places in an object.
namespace Ftl {
namespace {

// The second slot of a destructor: destroys the whole object and frees it the way its class wants.
Func* PluginParser::gnu_deleter(const ClassTable& t, u32 at) {
    SrcLoc loc{};
    Func* f = internal_func(
        interner().intern("__ftlx_deleting<" + type_key(t.c) + ">+" + std::to_string(at)), void_type, {ptr(void_type)});
    if (f->body) return f;
    Override in_f(fn_, f);
    f->locals.resize(f->params.size());
    Var* top = new_temp(ptr(void_type), loc);
    Expr* set = assign(var_ref(top, loc),
        cast(bin(ExprKind::Sub, long_type, cast(var_ref(f->params[0], loc), long_type), int_lit(at, long_type)),
            ptr(void_type)));
    Expr* e;
    if (Func* own = own_delete(t.c, true)) {
        e = call(own, {var_ref(top, loc), int_lit(0, ulong_type)}, loc);
    } else {
        e = comma(destroy_any(deref(cast(var_ref(top, loc), ptr(t.c)), loc)),
            class_release(t.c, var_ref(top, loc), int_lit(t.c->size, ulong_type), false, false, loc));
    }
    f->body = block_of({expr_stmt(set, loc), expr_stmt(cast(e, void_type), loc)}, loc);
    return f;
}

// The outermost class whose word is at 'word' in c, and where it begins.
static Pair<Type*, u32> word_owner(Type* c, u32 word) {
    for (auto& [b, off] : subobjects(c))
        if (b->sd->polymorphic && off + b->sd->cid_offset == word) return {b, off};
    fatal(SrcLoc{}, "internal: class table of '{}'", Types::display(c));
}
Vec<PluginParser::TableWord> PluginParser::gnu_words(const ClassTable& t) {
    auto [own, at] = word_owner(t.c, t.word);
    Vec<TableWord> w{-i64(t.word), gnu_type(t.c)};
    Vec<Func*> fs(own->sd->vtable.begin(), own->sd->vtable.end());
    for (Func* f : fs) {
        SlotTarget one;
        if (f->method == S_dtor && first_pure(t.c)) {  // (there are no such objects; as g++ has it)
            w.push_back(0), w.push_back(0);
            continue;
        }
        Func *s = slot_target(t, f, &one), *d = f->method == S_dtor ? gnu_deleter(t, at) : nullptr;
        w.push_back(s);
        if (d) w.push_back(d);
        gnu_thunk(t, f, one, s, d, 0, 0);
    }
    return w;
}
static i64 slot_count(Type* t) {
    i64 n = 0;
    for (const Func* f : t->sd->vtable) n += 1 + (f->method == S_dtor);
    return n;
}
// g++'s order: the class's own, those of its bases, then those of each virtual base and its bases.
const PluginParser::TableGroup& PluginParser::gnu_group(Type* c) {
    if (auto it = ext().group_of_.find(c->sd); it != ext().group_of_.end()) return ext().groups_[it->second];
    TableGroup t{c, new_global("__ftlx_table<" + type_key(c) + ">", array(long_type, 1)), {}, {}};
    t.g->has_init = t.g->referenced = true;
    i64 size = 0;
    auto add = [&](u32 word, i32 node, i64 before, Type* own) {
        t.parts.push_back({.c = c, .g = t.g, .word = word, .node = node});
        t.first.push_back(8 * (size + before + GnuFirst));
        size += before + GnuFirst + slot_count(own);
    };
    if (c->sd->vbases.empty()) {
        Vec<u32> offs{c->sd->cid_offset};
        collect_cid_offsets(c, 0, offs);
        for (u32 o : offs) add(o, -1, 0, word_owner(c, o).first);
    } else {
        const Vec<BaseNode> ns = base_nodes(c, true);
        for (i32 in = 0; in < i32(ns.size()); ++in)  // (0: what is in no virtual base)
            for (usize i = 0; (!in || ns[usize(in)].virt) && i < ns.size(); ++i) {
                usize r = i;
                while (r && !ns[r].virt) r = usize(ns[r].up);
                if (r != usize(in) || !ns[i].t->sd->polymorphic || gnu_owner(ns, i, nullptr, 0) != i) continue;
                Vec<WordBefore> neg;
                words_before_slots(ns[i].t, ns[i].virt, neg);
                add(ns[i].off, i32(i), i64(neg.size()), ns[i].t);
            }
    }
    t.g->ty = array(long_type, size);
    ext().gnu_shared_.push_back({"_ZTV", c, t.g});
    ext().group_of_[c->sd] = ext().groups_.size();
    ext().groups_.push_back(std::move(t));
    return ext().groups_.back();
}
void PluginParser::gnu_fill_group(usize k) {
    Vec<TableWord> all;
    for (usize i = 0; i < ext().groups_[k].parts.size(); ++i) {
        const ClassTable t = ext().groups_[k].parts[i];
        for (const TableWord& w : t.node >= 0 ? gnu_words_virtual(t) : gnu_words(t)) all.push_back(w);
    }
    const TableGroup& t = ext().groups_[k];
    if (i64(all.size()) != t.g->ty->count)
        fatal(SrcLoc{}, "internal: the tables of '{}' have {} words, not {}", Types::display(t.c), all.size(),
            t.g->ty->count);
    data_words(t.g, all);
}

// Virtual bases. A class and all its bases, in g++'s order, a virtual one once; the first is the class itself. claimed:
// whose first word a virtual base's word is; lost: another base has that place. own: the class's own claim counts.
Vec<PluginParser::BaseNode> PluginParser::base_nodes(Type* c, bool own) {
    Vec<BaseNode> ns{{c, -1, 0, false, false, -1, 0}};
    auto virt = [&](Type* t) {
        for (usize k = 0; k < ns.size(); ++k)
            if (ns[k].virt && ns[k].t->sd == t->sd) return i32(k);
        return -1;
    };
    auto walk = [&](auto& self, usize at) -> void {
        for (const BaseSpec& b : ns[at].t->sd->bases) {
            u32 off = ns[at].off + b.offset;
            if (b.is_virtual) {
                if (i32 k = virt(b.ty); k >= 0) {
                    ++ns[usize(k)].paths;
                    continue;
                }
                for (const VBase& v : c->sd->vbases)
                    if (v.ty->sd == b.ty->sd) off = v.offset;
            }
            ns.push_back({b.ty, i32(at), off, b.is_virtual, false, -1, 1});
            self(self, ns.size() - 1);
        }
    };
    walk(walk, 0);
    if (c->sd->vbases.empty()) return ns;
    for (usize i = own ? 0 : 1; i < ns.size(); ++i) {
        auto [p, v] = primary_class(ns[i].t);
        if (!p || !v) continue;
        BaseNode& n = ns[usize(virt(p))];
        if (n.claimed < 0) n.claimed = i32(i);
        else ns[i].lost = true;
    }
    return ns;
}
bool PluginParser::nearly_empty(Type* c) {
    const StructDef* sd = c->sd;
    if (!sd->polymorphic || !sd->fields.empty() || sd->dsize != 8) return false;
    for (const BaseSpec& b : sd->bases)
        if (!b.is_virtual && (empty_class(b.ty) ? b.offset != 0 : !nearly_empty(b.ty))) return false;
    return true;
}
// The base whose word is the class's own; true: it is a virtual one.
Pair<Type*, bool> PluginParser::primary_class(Type* c) {
    for (const BaseSpec& b : c->sd->bases)
        if (!b.is_virtual && b.ty->sd->polymorphic) return {b.ty, false};
    if (c->sd->vbases.empty()) return {nullptr, false};
    if (auto it = ext().primaries_.find(c->sd); it != ext().primaries_.end()) return it->second;
    Type *free = nullptr, *first = nullptr;
    for (const BaseNode& n : base_nodes(c, false)) {
        if (!n.virt || !nearly_empty(n.t)) continue;
        if (!first) first = n.t;
        if (!free && n.claimed < 0) free = n.t;
    }
    if (!free) free = first;
    return ext().primaries_[c->sd] = {free, free != nullptr};
}

// What a class's table has before the distance to the whole object, the nearest first: the places of virtual bases; if
// the class is a virtual base itself, also the distance from it to each function's class.
void PluginParser::words_before_slots(Type* c, bool virt, Vec<WordBefore>& out) {
    auto [p, v] = primary_class(c);
    if (p) words_before_slots(p, v, out);
    for (const BaseNode& n : base_nodes(c, false))
        if (n.virt && none_of(out, [&](const WordBefore& x) { return x.v && x.v->sd == n.t->sd; }))
            out.push_back({n.t, nullptr});
    if (virt) vcalls(c, c, 0, out);
}
void PluginParser::vcalls(Type* c, Type* in, u32 off, Vec<WordBefore>& out) {
    auto [p, v] = primary_class(c);
    if (p && !v) vcalls(p, in, off, out);  // (it is where c is)
    for (Func* m : c->sd->methods) {
        if (!m->is_virtual || m->is_static || m->is_ctor) continue;
        if (none_of(out, [&](const WordBefore& x) {
                return x.f
                    && ((x.f->method == S_dtor && m->method == S_dtor) || overrides(m, x.f) || overrides(x.f, m));
            }))
            out.push_back({nullptr, m, in, off});
    }
    for (const BaseSpec& b : c->sd->bases)
        if (!b.is_virtual && !(p && !v && b.ty->sd == p->sd) && b.ty->sd->polymorphic)
            vcalls(b.ty, in, off + b.offset, out);
}
// A slot of node i's table, as g++ sees it. The classes with this word are followed from one to its primary base. root:
// the one that introduced the function. unused: it reaches the word only through a base that lost it to another, so
// nobody calls by this slot. first: the base the slot is for, which decides the thunk's name: the nearest that declares
// the function; if the result has to be moved, the nearest whose own table needs no move.
PluginParser::SlotRoot PluginParser::slot_root(
    const Vec<BaseNode>& ns, i32 i, usize slot, const std::function<i64(usize)>& at) {
    Vec<i32> path{i};
    while (true) {
        auto [p, v] = primary_class(ns[usize(path.back())].t);
        if (!p || slot >= p->sd->vtable.size()) break;
        i32 next = -1;
        for (usize k = 0; next < 0 && k < ns.size(); ++k)
            if (ns[k].t->sd == p->sd && (v ? ns[k].virt : !ns[k].virt && ns[k].up == path.back())) next = i32(k);
        if (next < 0) fatal(SrcLoc{}, "internal: '{}' has no base '{}'", Types::display(ns[0].t), Types::display(p));
        path.push_back(next);
    }
    SlotRoot r{path.back(), path.back(), true};
    Func* f = ns[usize(r.root)].t->sd->vtable[slot];
    const i64 word = at(usize(i));
    auto declares = [&](Type* t) {
        return any_of(t->sd->methods, [&](Func* m) {
            return m == f || (m->is_virtual && ((m->method == S_dtor && f->method == S_dtor) || overrides(m, f)));
        });
    };
    for (i32 k : path) {
        if (at(usize(k)) != word) break;
        if (!declares(ns[usize(k)].t)) continue;
        r.unused = false;
        break;
    }
    u32 oi = ns[usize(r.root)].off;
    Func* impl = subobject_overrider(ns[0].t, oi, f, &oi);
    const bool moves = gnu_moves(impl, f);
    for (i32 k : path) {
        Type* t = ns[usize(k)].t;
        if (moves && t->sd == impl->cls->sd) continue;
        if (moves ? gnu_moves(final_overrider(t, f), f) : !declares(t)) continue;
        r.first = k;
        if (at(usize(k)) != word) r.unused = true;
        break;
    }
    return r;
}

// Places the virtual bases behind the class's own part; returns the size.
u32 PluginParser::gnu_vbases(Type* st, u32& align, u32 align_as, u32 empties) {
    StructDef* sd = st->sd;
    align = max(align, align_as);
    sd->nvsize = sd->dsize, sd->nvalign = align;
    u32 off = sd->dsize;
    auto round = [](u32 o, u32 a) { return (o + a - 1) / a * a; };
    auto of = [&](Type* t) -> VBase& {
        return *std::ranges::find_if(sd->vbases, [&](const VBase& v) { return v.ty->sd == t->sd; });
    };
    Vec<BaseNode> ns = base_nodes(st, true);
    for (const BaseNode& n : ns) {
        if (!n.virt || n.claimed >= 0) continue;
        const u32 ba = n.t->sd->nvalign ? n.t->sd->nvalign : n.t->align;
        u32 at = 0;
        if (empty_class(n.t)) {
            if (empty_conflict(sd, n.t, at))
                for (at = round(off, ba); empty_conflict(sd, n.t, at);) at += ba;
            empties = max(empties, at + n.t->size);
        } else {
            for (at = round(off, ba); empty_conflict(sd, n.t, at);) at += ba;
            off = at + base_extent(n.t);
        }
        of(n.t).offset = at;
        align = max(align, ba);
    }
    auto place = [&](auto& self, usize i) -> u32 {
        const BaseNode& n = ns[i];
        if (!i) return 0;
        if (n.virt) return n.claimed >= 0 ? self(self, usize(n.claimed)) : of(n.t).offset;
        return self(self, usize(n.up)) + (n.off - ns[usize(n.up)].off);
    };
    for (usize i = 0; i < ns.size(); ++i)
        if (ns[i].virt) of(ns[i].t).offset = place(place, i);
    Vec<WordBefore> neg;
    words_before_slots(st, false, neg);
    for (usize k = 0; k < neg.size(); ++k)
        if (neg[k].v) of(neg[k].v).ptr_offset = u32(8 * (k + 3));  // (before the table's first slot)
    for (BaseSpec& b : sd->bases)
        if (b.is_virtual) b.offset = of(b.ty).offset;
    return max(off, empties);
}

// m overrides v, but its result has to be moved to be v's.
bool PluginParser::gnu_moves(Func* m, Func* v) {
    Type *a = m->ty->base, *r = v->ty->base;
    if ((a->kind != TypeKind::Ptr && a->kind != TypeKind::Ref) || a->kind != r->kind || !a->base->is_class()
        || !r->base->is_class() || a->base->sd == r->base->sd)
        return false;
    u32 off = 0, in = 0;
    return vbase_path(r->base, a->base, &in) || (is_base_of(r->base, a->base, &off) && off);
}

// The place of a base of c, seen from c, where c is the part of 'whole' at 'base' (null: c itself is the whole object).
i64 PluginParser::base_place(const Vec<BaseNode>& ns, usize i, Type* whole, u32 base) {
    usize r = i;
    while (r && !ns[r].virt) r = usize(ns[r].up);
    if (whole && r)
        for (const VBase& v : whole->sd->vbases)
            if (v.ty->sd == ns[r].t->sd) return i64(v.offset) - i64(base) + i64(ns[i].off) - i64(ns[r].off);
    return ns[i].off;
}
i32 PluginParser::node_at(const Vec<BaseNode>& ns, Type* t, u32 off) {
    for (usize i = 0; i < ns.size(); ++i)
        if (ns[i].t->sd == t->sd && ns[i].off == off) return i32(i);
    fatal(SrcLoc{}, "internal: '{}' isn't at {} in '{}'", Types::display(t), off, Types::display(ns[0].t));
}

// The outermost class with the same word as base i.
usize PluginParser::gnu_owner(const Vec<BaseNode>& ns, usize i, Type* whole, u32 base) {
    auto at = [&](usize k) { return base_place(ns, k, whole, base); };
    while (i) {
        const BaseNode& n = ns[i];
        usize by = n.virt ? 0 : ns.size();  // (as a part of another object a class may have the virtual base's place
                                            // that it lost when c stands alone)
        for (; by < ns.size(); ++by)
            if (auto [p, v] = primary_class(ns[by].t); v && p->sd == n.t->sd && at(by) == at(i)) break;
        if (by < ns.size()) i = by;
        else if (auto [p, v] = primary_class(ns[usize(n.up)].t); !n.virt && p && !v && p->sd == n.t->sd)
            i = usize(n.up);
        else break;
    }
    return i;
}
// The table for the word of a base of c (node: which), and where in it the word points.
Pair<Var*, i64> PluginParser::gnu_table(Type* c, i32 node, Type* whole, u32 base) {
    if (whole && whole->sd == c->sd) whole = nullptr;
    if (!whole) base = 0;
    const Vec<BaseNode> ns = base_nodes(c, true);
    const usize i = gnu_owner(ns, usize(node), whole, base);
    if (!whole) {
        const TableGroup& t = gnu_group(c);
        for (usize k = 0; k < t.parts.size(); ++k)
            if (t.parts[k].node == i32(i)) return {t.g, t.first[k]};
        fatal(SrcLoc{}, "internal: '{}' has no table for its base {}", Types::display(c), i);
    }
    Vec<WordBefore> neg;
    words_before_slots(ns[i].t, ns[i].virt, neg);
    const i64 first = 8 * (i64(neg.size()) + GnuFirst);
    for (const ClassTable& t : ext().tables_)
        if (t.c->sd == c->sd && t.node == i32(i) && t.base == base && t.whole->sd == whole->sd) return {t.g, first};
    Var* g = new_global("__ftlx_table<" + type_key(c) + "," + std::to_string(i) + "," + type_key(whole) + "+"
            + std::to_string(base) + ">",
        array(long_type, 1));
    g->has_init = g->referenced = true;
    ext().tables_.push_back({.c = c, .g = g, .whole = whole, .word = ns[i].off, .node = i32(i), .base = base});
    return {g, first};
}
Vec<PluginParser::TableWord> PluginParser::gnu_words_virtual(const ClassTable& t) {
    const Vec<BaseNode> ns = base_nodes(t.c, true);
    const BaseNode& own = ns[usize(t.node)];
    auto at = [&](usize k) { return base_place(ns, k, t.whole, t.base); };
    const i64 word = at(usize(t.node));
    Vec<WordBefore> neg;
    words_before_slots(own.t, own.virt, neg);
    Vec<TableWord> w;
    for (usize k = neg.size(); k-- > 0;) {
        i64 v = 0;
        if (neg[k].v) {
            for (usize i = 0; i < ns.size(); ++i)
                if (ns[i].virt && ns[i].t->sd == neg[k].v->sd) v = at(i) - word;
        } else {
            for (const BaseNode& n : ns) {
                if (!n.virt || n.t->sd != neg[k].in->sd) continue;
                u32 oi = n.off + neg[k].off;
                Func* impl = subobject_overrider(t.c, oi, neg[k].f, &oi);
                v = at(usize(node_at(ns, impl->cls, oi))) - word;
            }
        }
        w.push_back(v);
    }
    w.push_back(-word), w.push_back(gnu_type(t.c));
    Vec<Func*> fs(own.t->sd->vtable.begin(), own.t->sd->vtable.end());
    for (usize k = 0; k < fs.size(); ++k) {
        const SlotRoot x = slot_root(ns, t.node, k, at);
        Func* f = ns[usize(x.root)].t->sd->vtable[k];
        const bool dtor = f->method == S_dtor;
        if (x.unused || (dtor && (t.whole || first_pure(t.c)))) {
            w.push_back(0);
            if (dtor) w.push_back(0);
            continue;
        }
        SlotTarget how{t.c, nullptr, ns[usize(x.root)].off, ns[usize(x.root)].off, 0};
        how.impl = subobject_overrider(t.c, how.at, f, &how.to);
        how.delta = at(usize(node_at(ns, how.impl->cls, how.to))) - word;
        Func *s = how.impl, *d = dtor ? gnu_deleter(t, own.off) : nullptr;
        if (s->is_pure) s = rt_func("__ftl_pure_virtual");
        else if (use(s); how.delta || gnu_moves(s, f))
            s = adjuster("__ftlx_adjust<" + String(interner().name(t.g->name)) + "," + std::to_string(t.word) + ","
                    + std::to_string(k) + ">",
                f, how);
        w.push_back(s);
        if (d) w.push_back(d);
        if (t.whole) continue;
        usize r = usize(x.first);
        while (r && !ns[r].virt) r = usize(ns[r].up);
        if (!r) gnu_thunk(t, f, how, s, d, 0, 0);
    }
    return w;
}

// The addresses of all tables an object's words get while it is built (g++'s VTT): its own; those of each base with
// virtual bases, as that part of this object; the words that depend on where the virtual bases are; the virtual bases'.
const PluginParser::VttForm& PluginParser::vtt_form(Type* c) {
    if (auto it = ext().vtt_forms_.find(c->sd); it != ext().vtt_forms_.end()) return it->second;
    VttForm f;
    auto add = [&](auto& self, Type* a, u32 base, bool top) -> void {
        if (a->sd->vbases.empty()) return;
        if (!top) f.parts.push_back({a, base, f.words.size()});
        const Vec<BaseNode> ns = base_nodes(a, true);
        f.words.push_back({a, base, 0});
        for (const BaseSpec& b : a->sd->bases)
            if (!b.is_virtual) self(self, b.ty, base + b.offset, false);
        for (usize i = 1; i < ns.size(); ++i) {
            const BaseNode& n = ns[i];
            bool via = false;
            for (usize k = i; k; k = usize(ns[k].up)) via |= ns[k].virt;
            if (!n.t->sd->polymorphic || (n.t->sd->vbases.empty() && !via)) continue;
            if (auto [p, v] = primary_class(ns[usize(n.up)].t); !n.virt && p && !v && p->sd == n.t->sd) continue;
            if (top) f.second.push_back({i32(i), f.words.size()});
            f.words.push_back({a, base, i32(i)});
        }
        for (usize i = 1; top && i < ns.size(); ++i)
            if (ns[i].virt) self(self, ns[i].t, ns[i].off, false);
    };
    add(add, c, 0, true);
    return ext().vtt_forms_[c->sd] = std::move(f);
}
Var* PluginParser::vtt_var(Type* c) {
    if (auto it = ext().vtt_vars_.find(c->sd); it != ext().vtt_vars_.end()) return it->second;
    const VttForm& f = vtt_form(c);
    Var* g = new_global("__ftlx_vtt<" + type_key(c) + ">", array(long_type, i64(f.words.size())));
    g->has_init = g->referenced = true;
    g->data().assign(8 * f.words.size(), 0);
    for (usize i = 0; i < f.words.size(); ++i) {
        auto [t, first] = gnu_table(f.words[i].a, f.words[i].node, c, f.words[i].base);
        g->relocs().push_back({u32(8 * i), -1, t, first});
    }
    ext().gnu_shared_.push_back({"_ZTT", c, g});
    return ext().vtt_vars_[c->sd] = g;
}
Var* PluginParser::vtt_next() {
    if (!ext().vtt_next_) {
        ext().vtt_next_ = new_global("__ftlx_vtt_next", long_type);
        ext().vtt_next_->tls = ext().vtt_next_->referenced = true;
    }
    return ext().vtt_next_;
}
// Where the addresses for obj, of class c, are: as a part of what is being built, seen from the outermost object or
// from 'this'.
Expr* PluginParser::vtt_address(Type* c, Expr* obj) {
    SrcLoc loc{};
    Vec<Pair<Type*, u32>> path;
    Type* t = Types::unqual(c);
    Var* self = nullptr;
    for (Expr* e = obj;;) {
        self = nullptr;
        while (e->kind == ExprKind::Cast || (e->kind == ExprKind::AddrOf && e->a)) e = e->a;
        if (e->kind == ExprKind::Deref) {
            Expr* p = e->a;
            while (p->kind == ExprKind::Cast) p = p->a;
            if (p->kind == ExprKind::AddrOf) {
                e = p->a;
                continue;
            }
            e = p;
        }
        if (e->kind == ExprKind::Var) {
            self = e->var;
            if (auto it = ext().parts_.find(e->var); it != ext().parts_.end()) {
                e = it->second;
                continue;
            }
            break;
        }
        if (e->kind != ExprKind::Member || !e->a->ty->is_struct()) break;
        Type* up = Types::unqual(e->a->ty);
        bool part = false;
        for (const BaseSpec& b : up->sd->bases) part |= !b.is_virtual && b.ty->sd == t->sd && b.offset == u32(e->ival);
        for (const VBase& v : up->sd->vbases) part |= v.ty->sd == t->sd && v.offset == u32(e->ival);
        if (!part) break;
        path.push_back({t, u32(e->ival)});
        t = up, e = e->a;
    }
    usize k = 0;
    Type* in = t;
    for (usize i = path.size(); i-- > 0;) {
        const VttForm& f = vtt_form(in);
        auto it = std::ranges::find_if(
            f.parts, [&](const VttPart& p) { return p.t->sd == path[i].first->sd && p.off == path[i].second; });
        if (it == f.parts.end())
            fatal(loc, "internal: '{}' as a part of '{}' has no tables", Types::display(path[i].first),
                Types::display(in));
        k += it->at, in = path[i].first;
    }
    Expr* base = nullptr;
    if (auto it = ext().vtts_.find(fn_); it != ext().vtts_.end() && self == it->second.first && fn_->cls->sd == t->sd)
        base = var_ref(it->second.second, loc);
    if (!base) base = cast(addr_of(var_ref(vtt_var(t), loc)), long_type);
    return k ? bin(ExprKind::Add, long_type, base, int_lit(i64(8 * k), long_type)) : base;
}
// A constructor or destructor begins: where its tables are. sub: it was called for a part of an object.
Expr* PluginParser::gnu_enter(Type* cls, Expr* self, Var* sub) {
    SrcLoc loc{};
    if (!fn_ || !fn_->cls || fn_->cls->sd != cls->sd || !(fn_->is_ctor || fn_->method == S_dtor)) return nullptr;
    Expr* p = self->kind == ExprKind::Deref ? self->a : nullptr;
    while (p && p->kind == ExprKind::Cast) p = p->a;
    if (!p || p->kind != ExprKind::Var || p->var != this_var_) return nullptr;
    Var* v = new_temp(long_type, loc);
    Expr* own = cast(addr_of(var_ref(vtt_var(cls), loc)), long_type);
    ext().vtts_[fn_] = {p->var, v};
    return assign(var_ref(v, loc),
        cond_of({long_type, bin(ExprKind::Ne, int_type, var_ref(sub, loc), int_lit(0, int_type)),
                    var_ref(vtt_next(), loc), own},
            loc));
}
// One is about to be called for a part of an object; arg: the part's address.
Expr* PluginParser::gnu_pass(Type* base, Expr* arg) {
    return assign(var_ref(vtt_next(), SrcLoc{}), vtt_address(base, arg));
}

// The virtual base v of obj: the class table has its place. While 'this' is being built its word may not be set yet.
Expr* PluginParser::gnu_vbase(Expr* obj, const VBase& v) {
    SrcLoc loc{};
    Expr* set = nullptr;
    if (fn_ && !is_pure(obj)) set = pin_address(obj, obj->ty, loc);
    auto load = [&](Expr* a) { return pun(deref(cast(a, ptr(long_type)), loc)); };
    Expr* p = obj->kind == ExprKind::Deref ? obj->a : nullptr;
    while (p && p->kind == ExprKind::Cast) p = p->a;
    auto it = ext().vtts_.find(fn_);
    const bool self = fn_ && it != ext().vtts_.end() && p && p->kind == ExprKind::Var && p->var == it->second.first
        && fn_->cls->sd == obj->ty->sd;
    Expr* at = cast(addr_of(obj), long_type);
    Expr* table = self ? load(var_ref(it->second.second, loc)) : load(at);
    Expr* place = load(bin(ExprKind::Sub, long_type, table, int_lit(v.ptr_offset, long_type)));
    return un(ExprKind::Deref, v.ty,
        cast(comma(set, bin(ExprKind::Add, long_type, cast(addr_of(obj), long_type), place)), ptr(v.ty)));
}
// A thrown pointer p caught as one to a virtual base; code: -1 - its place in the class table.
Expr* PluginParser::gnu_caught(Var* p, Var* code, SrcLoc loc) {
    auto load = [&](Expr* a) { return pun(deref(cast(a, ptr(long_type)), loc)); };
    // What is above is added by the caller: the place in the virtual base.
    Expr* low = cast(
        cast(bin(ExprKind::Sub, long_type, int_lit(-1, long_type, loc), var_ref(code, loc)), uint_type), long_type);
    Expr* place = bin(ExprKind::Sub, long_type, load(var_ref(p, loc)), low);
    return bin(ExprKind::Add, long_type, var_ref(p, loc), load(place));
}
// The words of an object of class c, which has virtual bases.
Expr* PluginParser::gnu_store(Type* c, Expr* obj) {
    SrcLoc loc{};
    const VttForm& f = vtt_form(c);
    const Vec<BaseNode> ns = base_nodes(c, true);
    auto load = [&](Expr* a) { return pun(deref(cast(a, ptr(long_type)), loc)); };
    auto word = [&](usize k) {
        return load(bin(ExprKind::Add, long_type, vtt_address(c, obj), int_lit(i64(8 * k), long_type)));
    };
    Expr* r = nullptr;
    auto put = [&](usize i, Expr* v) {
        usize root = i;
        while (root && !ns[root].virt) root = usize(ns[root].up);
        Expr* at = bin(ExprKind::Add, long_type, cast(addr_of(obj), long_type),
            int_lit(i64(ns[i].off) - i64(ns[root].off), long_type));
        if (root)
            for (const VBase& b : c->sd->vbases)
                if (b.ty->sd == ns[root].t->sd)
                    at = bin(ExprKind::Add, long_type, at,
                        load(bin(ExprKind::Sub, long_type, word(0), int_lit(b.ptr_offset, long_type))));
        r = comma(r, assign(load(at), v));
    };
    for (usize i = 1; i < ns.size(); ++i) {
        const BaseNode& n = ns[i];
        if (!n.t->sd->polymorphic) continue;
        auto it = std::ranges::find_if(f.second, [&](const auto& x) { return x.first == i32(i); });
        if (it != f.second.end()) {
            put(i, word(it->second));
        } else if (auto [p, v] = primary_class(ns[usize(n.up)].t); !p || v || p->sd != n.t->sd) {
            auto [t, first] = gnu_table(c, i32(i), nullptr, 0);
            put(i, bin(ExprKind::Add, long_type, cast(addr_of(var_ref(t, loc)), long_type), int_lit(first, long_type)));
        }
    }
    put(0, word(0));
    return r;
}

// delete p, where p's class has a virtual destructor: the object's own second slot does all of it. old: FTLC's way, for
// constant evaluation.
Expr* PluginParser::gnu_delete(Type* t, Var* p, Expr* old, SrcLoc loc) {
    Func* d = nullptr;
    for (Func* v : t->sd->vtable)
        if (v->method == S_dtor) d = v;
    Func* f =
        internal_func(interner().intern("__ftlx_delete_by_slot<" + type_key(t) + ">"), void_type, {ptr(void_type)});
    if (!f->body) {
        Override in_f(fn_, f);
        f->locals.resize(f->params.size());
        Expr* table =
            member(un(ExprKind::Deref, t, cast(var_ref(f->params[0], loc), ptr(t))), t->sd->cid_offset, long_type);
        call_address(f, func(void_type, {ptr(void_type)}, false), 1, entry_of(table, gnu_slot(d) + 1));
    }
    return cond_of({void_type, call(rt("__builtin_is_constant_evaluated"), {}, loc), cast(old, void_type),
                       cast(call(f, {cast(var_ref(p, loc), ptr(void_type))}, loc), void_type)},
        loc);
}

}
}
