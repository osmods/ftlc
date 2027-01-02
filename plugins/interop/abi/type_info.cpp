// type_info, typeid and dynamic_cast as g++ has them.
// classes as g++ and clang have them (the Itanium C++ ABI). A class's table is that of classes/tables.cpp changed to:
// the distance from the word to the whole object, type_info, then what the object's word points to: the slots, a
// destructor taking two (destroy; destroy and free).
namespace Ftl {
namespace {

static Vec<Pair<Type*, u32>> subobjects(Type* c);


// A function that only a library built in the other form has (-fabi=gnu, -fabi=ftlc): said here, else it would just be
// missing.
void PluginParser::other_form(Func* f) {
    if (Ftlx::dyn.libs.empty() || f->body || f->lazy || !f->referenced || f->runtime || !cxx()) return;
    String n = linking_name(f);
    if (n.empty()) return;
    n = n.substr(0, n.rfind('@') + 1) + ftlc_public_version + (Ftlx::itanium ? "" : "-gnu");
    const String symbol = Ftlx::itanium ? String() : gnu_symbol(f);
    for (const Ftlx::Library& l : Ftlx::dyn.libs)
        if (l.defines.contains(n) || (!symbol.empty() && l.defines.contains(symbol)))
            fatal(f->loc,
                "'{}' is in '{}', which was built with -fabi={}, and this file with -fabi={}: build both with the same",
                signature(f), l.path, Ftlx::itanium ? "ftlc" : "gnu", Ftlx::itanium ? "gnu" : "ftlc");
}

// The place of f in the tables of its class: FTLC's number, and one more for a destructor before it.
i64 PluginParser::gnu_slot(const Func* f) {
    const auto& fs = f->cls->sd->vtable;
    i64 k = f->vslot;
    for (i32 i = 0; i < f->vslot; ++i) k += fs[usize(i)]->method == S_dtor;
    return k;
}

// A variable of a library, by its symbol.
Var* PluginParser::gnu_outside(const String& symbol) {
    Var*& v = ext().gnu_vars_[symbol];
    if (!v) {
        v = new_global("__ftlx_outside<" + symbol + ">", long_type);
        v->referenced = v->written = true;
        ext().var_imports[v] = symbol;
    }
    return v;
}

// The function whose file has the tables and the type_info of its class; null: every file that needs them has its own.
Func* PluginParser::gnu_key(const Type* c) const {
    if (!c->sd->tmpl && !c->sd->spec_of)
        for (Func* m : c->sd->methods)
            if (m->is_virtual && !m->is_pure && !m->is_ctor && !m->implicit && !everywhere(m)) return m;
    return nullptr;
}
// Apple's type_info, on ARM64: two objects for one type are the same if both have this bit in the address of their name;
// else their names' addresses are compared.
static constexpr i64 apple_many = i64(u64{1} << 63);

// type_info of any type. libstdc++ has those of the fundamental types and of pointers to them; the others are made
// here, as g++ does.
Var* PluginParser::gnu_type_info(Type* t) {
    t = Types::unqual(t);
    if (t->is_struct() && !t->mem_of && (t->sd->user_class || t->sd->tmpl || t->sd->spec_of)) return gnu_type(t);
    GnuSymbol o{"_ZTI", {}};
    String key;
    const bool named = gnu_symbol_type(t, o) && put_type(t, key);
    const bool member = t->mem_of, pointer = t->is_ptr() && !t->nullp && !member;
    auto declared = [](Type* x) {
        return x->is_struct() && !x->mem_of && x->sd && !x->sd->complete;
    };  // (struct S; and nothing more in this file)
    auto plain = [&](Type* x) {
        return (x->kind == TypeKind::Void || x->is_arith() || (x->is_ptr() && x->nullp)
                   || (x->is_struct() && !declared(x)))
            && !x->mem_of && !x->is_enum && !is_cplx(x)
            && !(x->is_struct() && (x->sd->user_class || x->sd->tmpl || x->sd->spec_of));
    };
    if (named
        && (plain(t)
            || (pointer && plain(Types::unqual(Types::pointee(t))) && !(Types::pointee(t)->cv & Type::cv_volatile))))
        return gnu_outside(o.r);
    if (!named) key = "typeid of " + type_key(t);
    Var*& g = ext().gnu_infos_[key];
    if (g) return g;
    Var* const made = g = new_global("__ftlx_rtti<" + key + ">", array(long_type, 1));
    made->has_init = made->referenced = true;
    const char* kind = t->is_enum                   ? "_ZTVN10__cxxabiv116__enum_type_infoE"
                       : t->kind == TypeKind::Array ? "_ZTVN10__cxxabiv117__array_type_infoE"
                       : t->kind == TypeKind::Func  ? "_ZTVN10__cxxabiv120__function_type_infoE"
                       : member                     ? "_ZTVN10__cxxabiv129__pointer_to_member_type_infoE"
                       : pointer                    ? "_ZTVN10__cxxabiv119__pointer_type_infoE"
                       : declared(t)                ? "_ZTVN10__cxxabiv117__class_type_infoE"
                                                    : "_ZTVN10__cxxabiv123__fundamental_type_infoE";
    Vec<TableWord> w{0, 0};
    bool complete = !declared(
        t);  // (one with a class that isn't complete here stays in this file: its flag differs from other files')
    if (pointer || member) {
        Type* to = pointer ? Types::pointee(t) : t->base;
        i64 flags = to->cv & 3;
        auto open = [&](Type* c) { c = c->elem(); return c->is_struct() && c->sd && !c->sd->complete; };
        for (Type* x = to; x->is_ptr() || x->kind == TypeKind::Array; x = x->base)
            if (open(x->base)) flags |= 8;
        if (open(to)) flags |= 8;
        if (member && open(t->mem_of)) flags |= 16;
        if (to->kind == TypeKind::Func) {
            if (member && t->kind == TypeKind::Ptr) flags = flags & ~3;
            if (to->nx) {
                flags |= 64;
                Type* f = arena().make<Type>(*to);
                f->nx = false, f->ptr_cache = nullptr, to = f;
            }
        }
        complete = !(flags & 24);
        w.push_back(flags), w.push_back(gnu_type_info(to));
        if (member) w.push_back(gnu_type_info(t->mem_of));
    }
    data_words(made, w);
    made->relocs().push_back({0, -1, gnu_outside(kind), 16});
    made->relocs().push_back(
        {8, i32(str_literal(((named && complete) || Ftlx::apple ? "" : "*") + (named ? o.r.substr(4) : mangle(t)), SrcLoc{})->ival), nullptr,
            Ftlx::apple && named && complete ? apple_many : 0});
    if (named && complete) ext().gnu_infos_named_.push_back({made, o.r});
    return made;
}
// typeid(t): the object itself with g++'s library. FTLC's own type_info has nothing but the name, so it is what stands
// behind the first word; its name() leaves out the '*' in front of a name that only this file knows.
Expr* PluginParser::gnu_typeid(Type* t, Type* as, SrcLoc loc) {
    Expr* at = cast(addr_of(var_ref(gnu_type_info(t), loc)), ptr(long_type));
    if (Ftlx::other_std) return un(ExprKind::Deref, as, cast(at, ptr(as)));
    if (!exchange(ext().gnu_name_done_, true))
        for (Func* f : as->sd->methods) {
            if (interner().name(f->method) != "name") continue;
            f->params.clear(), f->lazy = nullptr;
            for (Type* p : f->ty->params) f->params.push_back(new_var(0, p));
            f->locals = f->params;
            Override in_f(fn_, f);
            auto name = [&] { return deref(cast(var_ref(f->params[f->hidden - 1], loc), ptr(f->ty->base)), loc); };
            Expr* starred = bin(ExprKind::Eq, int_type, cast(deref(name(), loc), int_type), int_lit('*', int_type));
            f->body = block_of(
                {return_of(
                    cond_of({f->ty->base, starred, addr_of(index(name(), int_lit(1, long_type), loc)), name()}, loc),
                    loc)},
                loc);
        }
    return un(ExprKind::Deref, as, cast(addr_of(index(at, int_lit(1, long_type), loc)), ptr(as)));
}
// The library throws: typeid(*null), and a dynamic_cast to a reference that can't be.
Expr* PluginParser::gnu_bad(const char* symbol, SrcLoc loc) {
    Func*& f = ext().gnu_bad_[symbol];
    if (!f) {
        f = internal_func(interner().intern("__ftlx" + String(symbol)), void_type, {});
        import_function(f, symbol);
    }
    return call(f, {}, loc);
}

// type_info of a class: the address of the table of its kind in libstdc++, the name ('*' in front if no other file can
// name the type: then only the address counts), the bases.
Var* PluginParser::gnu_type(Type* c) {
    Var*& g = ext().gnu_types_[c->sd];
    if (g) return g;
    String n;
    GnuSymbol o{"", {}};
    const bool named = put_type(c, n) && gnu_symbol_type(c, o);
    if (named)  // (the same template's class of another file of the program)
        if (const auto same = ext().gnu_infos_.find("class " + o.r); same != ext().gnu_infos_.end())
            return g = same->second;
    g = new_global("__ftlx_rtti<" + type_key(c) + ">", array(long_type, 1));
    if (named) ext().gnu_infos_["class " + o.r] = g;
    Var* const made = g;  // (the bases' are added to the same map)
    made->has_init = made->referenced = true;
    ext().gnu_shared_.push_back({"_ZTI", c, made});
    const auto& bases = c->sd->bases;
    const bool one = bases.size() == 1 && !bases[0].is_virtual && !bases[0].offset && bases[0].is_public;
    const char* kind = bases.empty() ? "_ZTVN10__cxxabiv117__class_type_infoE"
                       : one         ? "_ZTVN10__cxxabiv120__si_class_type_infoE"
                                     : "_ZTVN10__cxxabiv121__vmi_class_type_infoE";
    Vec<TableWord> w{0, 0};
    if (one) {
        w.push_back(gnu_type(bases[0].ty));
    } else if (!bases.empty()) {
        i64 flags = 0;  // 1: a base is there more than once; 2: a virtual base is reached in more than one way
        std::set<StructDef*> plain, virt;
        auto walk = [&](auto& self, Type* t, bool is_virtual) -> void {
            if (plain.contains(t->sd) || (!is_virtual && virt.contains(t->sd))) flags |= 1;
            const bool seen = virt.contains(t->sd);
            if (is_virtual && seen) flags |= 2;
            (is_virtual ? virt : plain).insert(t->sd);
            if (seen && is_virtual) return;
            for (const BaseSpec& b : t->sd->bases) self(self, b.ty, b.is_virtual);
        };
        walk(walk, c, false);
        auto place = [&](const BaseSpec& b) {
            for (const VBase& v : c->sd->vbases)
                if (b.is_virtual && v.ty->sd == b.ty->sd) return -i64(v.ptr_offset);
            return i64(b.offset);
        };
        w.push_back(flags | i64(bases.size()) << 32);
        for (const BaseSpec& b : bases)
            w.push_back(gnu_type(b.ty)),
                w.push_back(i64(u64(place(b)) << 8) | (b.is_public ? 2 : 0) | (b.is_virtual ? 1 : 0));
    }
    data_words(made, w);
    made->relocs().push_back({0, -1, gnu_outside(kind), 16});
    made->relocs().push_back({8, i32(str_literal(named ? o.r : (Ftlx::apple ? "" : "*") + mangle(c), SrcLoc{})->ival), nullptr,
        Ftlx::apple && named && !gnu_key(c) ? apple_many : 0});
    return made;
}

// The distance dynamic_cast adds to a pointer to 'from', or LONG_MIN. p: the pointer.
Expr* PluginParser::gnu_cast(Type* from, Type* to, Var* p) {
    SrcLoc loc{};
    if (!ext().gnu_cast_) {
        ext().gnu_cast_ = internal_func(interner().intern("__ftlx_dynamic_cast"), long_type,
            {long_type, ptr(long_type), ptr(long_type), long_type});
        ext().gnu_cast_->is_noexcept = true;
        if (!Ftlx::dyn.shared
            && none_of(Ftlx::dyn.libs, [](const Ftlx::Library& l) { return l.defines.contains("__dynamic_cast"); }))
            fatal(SrcLoc{}, "dynamic_cast with -fabi=gnu is libstdc++'s: add --libc=system");
        import_function(ext().gnu_cast_, "__dynamic_cast");
    }
    auto type = [&](Type* t) { return cast(addr_of(var_ref(gnu_type(t), loc)), ptr(long_type)); };
    Var* r = new_temp(long_type, loc);
    // -1: nothing is known about how the two lie.
    Expr* get = assign(
        var_ref(r, loc), call(ext().gnu_cast_, {var_ref(p, loc), type(from), type(to), int_lit(-1, long_type)}, loc));
    return comma(get,
        cond_of({long_type, bin(ExprKind::Ne, int_type, var_ref(r, loc), int_lit(0, long_type)),
                    bin(ExprKind::Sub, long_type, var_ref(r, loc), var_ref(p, loc)), int_lit(LONG_MIN, long_type)},
            loc));
}

}
}
