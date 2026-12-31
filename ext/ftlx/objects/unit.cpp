// ftlc-ext, -c -fobject-code: what a file offers to the others.
namespace Ftl {
namespace {

// The functions of the C library that the file's own code calls and that are compiled into it: another file's version can't take their place.
Vec<String> ftlx_compiled_in(const Program& prog) {
    Vec<const Func*> calls;
    Vec<const Var*> vars;
    for (const Func* f : prog.funcs)
        if (!f->runtime && f->body) ftlx_scan(f->body, calls, vars);
    UnorderedSet<const Func*> seen;
    Vec<String> r;
    for (const Func* c : calls) {
        while (c->link) c = c->link;
        if (!c->c_runtime || c->user_def || c->cls || prog.ext.imports.contains(c) || !seen.insert(c).second) continue;
        if (StringView n = interner().name(c->name); !n.starts_with("__")) r.emplace_back(n);
    }
    sort(r);
    return r;
}

// A .o file: copies of an inline function have one address, the link keeps the first. (An instance gets its body late.)
void Parser::ftlx_unit_inline() {
    for (usize k = 0; k < func_by_id_.size(); ++k) {     Func* f = func_by_id_[k];
        if (!f->body || f->runtime || prog_.ext.imports.contains(f) || !ftlx_everywhere(f) || !ftlx_exported_.insert(f).second) continue;
        const String name = ftlx_cxx_name(f), twin = ftlx_gnu_twin(f);
        if (!name.empty()) ftlx_unit_name(name, true, false), prog_.ext.exports.push_back({name, k});
        if (!twin.empty() && twin != name)
            ftlx_unit_name(twin, true, false), prog_.ext.exports.push_back({twin, ftlx_split(f) ? ftlx_id(ftlx_gnu_part(f)) : k});
    }
}

}
}
