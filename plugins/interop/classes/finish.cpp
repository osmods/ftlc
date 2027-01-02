// What asked for a class's number reads its table; also in static data.
namespace Ftl {
namespace {

// In place of FTLC's finish_polymorphism: every function that switched over class numbers reads the table.
void PluginParser::finish_tables() {
    SrcLoc loc{};
    auto returns = [&](Func* f, Expr* r) { f->body = block_of({return_of(r, loc)}, loc); };
    while (ext().filled_ < ext().tables_.size() || gnu_fill_next())
        if (ext().filled_ < ext().tables_.size()) fill_table(ext().tables_[ext().filled_++]);
    for (; ext().thrown_filled_ < ext().thrown_.size(); ++ext().thrown_filled_)
        fill_thrown(ext().thrown_[ext().thrown_filled_]);
    for (; ext().callables_filled_ < ext().new_callables_.size(); ++ext().callables_filled_) {
        CallableRecord c = ext().new_callables_[ext().callables_filled_];
        data_words(c.g, {c.manage, c.call, -c.number});
    }
    for (usize i = 0; i < dynamic_cast_offsets_.size(); ++i) {
        DynamicCastOffset d = dynamic_cast_offsets_[i];
        if (d.f->body) continue;
        Override in_f(fn_, d.f);
        if (Ftlx::itanium) {
            d.f->locals.resize(d.f->params.size());
            if (d.target) returns(d.f, gnu_cast(d.from, d.target, d.f->params[1]));
            else
                returns(d.f,
                    bin(ExprKind::Add, long_type, entry_of(var_ref(d.f->params[0], loc), GnuTop),
                        int_lit(d.from->sd->cid_offset, long_type)));
            continue;
        }
        bool down = d.target && d.from->sd != d.target->sd && is_base_of(d.from, d.target, nullptr)
            && public_base(d.from, d.target);
        returns(d.f,
            call(rt_func("__ftl_x_dcast"),
                {cast(var_ref(d.f->params[0], loc), ptr(long_type)),
                    d.target ? cast(addr_of(var_ref(type_record(d.target), loc)), ptr(long_type))
                             : int_lit(0, ptr(long_type), loc),
                    int_lit(d.from->sd->cid_offset, long_type), int_lit(down, int_type)},
                loc));
    }
    for (auto& [t, f] : dsize_funcs_)
        if (!f->body) {
            Override in_f(fn_, f);
            // G++: ::delete gets the static size.
            returns(f,
                Ftlx::itanium ? int_lit(t->size, ulong_type)
                              : cast(entry_of(var_ref(f->params[0], loc), TabSize), ulong_type));
        }
    for (int destroying = 0; destroying < 2; ++destroying)
        for (auto& [t, f] : destroying ? ddel_funcs_ : mdel_funcs_) {
            if (f->body) continue;
            if (Ftlx::itanium) {  // (only for ::delete: gnu_delete)
                Override in_f(fn_, f);
                returns(f, int_lit(0, int_type));
                continue;
            }
            if (!ext().release_) {
                ext().release_ = internal_func(
                    interner().intern("__ftlx_release"), void_type, {ptr(void_type), ulong_type, long_type});
                call_address(ext().release_, func(void_type, {ptr(void_type), ulong_type}, false), 2, nullptr);
            }
            Override in_f(fn_, f);
            f->locals.resize(f->params.size());
            auto own = [&] { return entry_of(var_ref(f->params[0], loc), destroying ? TabDestroy : TabDelete); };
            Expr* c = call(ext().release_,
                {var_ref(f->params[1], loc), destroying ? int_lit(0, ulong_type) : var_ref(f->params[2], loc), own()},
                loc);
            returns(f,
                cond_of({int_type, bin(ExprKind::Ne, int_type, own(), int_lit(0, long_type)),
                            comma(c, int_lit(1, int_type)), int_lit(0, int_type)},
                    loc));
        }
    if (dyn_typeid_ && !dyn_typeid_->body) {
        Override in_f(fn_, dyn_typeid_);
        Expr* info = entry_of(var_ref(dyn_typeid_->params[0], loc), Ftlx::itanium ? i64(GnuType) : i64(TabType));
        if (Ftlx::itanium && !Ftlx::other_std)
            info = bin(ExprKind::Add, long_type, info, int_lit(8, long_type));  // (gnu_typeid)
        returns(dyn_typeid_, cast(info, dyn_typeid_->ty->base));
    }
    for (; dispatch_checked_ < dispatch_order_.size(); ++dispatch_checked_) {
        Func* f = dispatch_order_[dispatch_checked_];
        Func* d = dispatchers_[f];
        Override in_d(fn_, d);
        Var* self = d->params[f->hidden - 1];
        Expr* table =
            member(un(ExprKind::Deref, f->cls, var_node(self, self->ty, loc)), f->cls->sd->cid_offset, long_type);
        d->attrs &= u16(~(FnAttr::Pure | FnAttr::Const));
        if (Ftlx::arm64) f = reads_double(f);
        const i64 slot = Ftlx::itanium ? gnu_slot(f) : TabFirst + f->vslot;
        Override order(this_first_, Ftlx::windows);
        call_address(d, d->ty, d->params.size(), entry_of(table, slot));
        check_long_double(d, f->ty, entry_of(table, slot));
    }
    // Objects made at compile time need the tables of their classes.
    for (; ext().scanned_ < prog_.globals.size(); ++ext().scanned_) image_classes(prog_.globals[ext().scanned_], false);
}

// The class numbers in constant data. write: they become the tables' addresses.
bool PluginParser::image_classes(Var* g, bool write) {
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
            auto [t, first] = word_table(c, o);
            if (!write) continue;
            std::memset(g->data().data() + at + o, 0, 8);
            g->relocs().push_back({u32(at + o), -1, t, first});
        }
    };
    auto walk = [&](auto& self, Type* t, usize at, bool whole) -> void {
        t = Types::unqual(t);
        if (t->kind == TypeKind::Array && t->base && t->count > 0 && t->base->size && has_words(t->base)) {
            for (i64 k = 0; k < t->count; ++k) self(self, t->base, at + usize(k) * t->base->size, true);
            return;
        }
        if (!t->is_struct() || !has_words(t)) return;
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
void PluginParser::finish_classes() {
    if (!Ftlx::class_tables) return;
    for (usize i = 0; i < prog_.globals.size(); ++i) image_classes(prog_.globals[i], true);
    for (usize i = 0; Ftlx::itanium && i < prog_.globals.size(); ++i) gnu_image(prog_.globals[i]);
}

}
}
