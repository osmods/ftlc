// The declaration of a function template as g++ and clang write it into the names of its instances.
// FTLC's pattern keeps the types as far as deduction needs them. Here it is built once more with Plugin::exact_words.on
// set: then T::type keeps its name, and expressions (decltype, computed sizes and values, constraints) are read by
// read_expr() into the pieces of g++'s notation. A count or value at or below expr_base stands for such an expression.
// What isn't understood sets Ftlx::inexact, and the function keeps ftlc's own name.
namespace Ftl {
namespace {

using ExprPieces = Vec<PluginParser::ExprPiece>;
static void append_pieces(ExprPieces& to, ExprPieces&& from) {
    for (auto& p : from) to.push_back(std::move(p));
}
static ExprPieces text_piece(const String& s) {
    ExprPieces r;
    r.emplace_back().text = s;
    return r;
}
static String sized_name(StringView n) { return std::to_string(n.size()) + String(n); }
ExprPieces PluginParser::not_understood() { return Ftlx::inexact = true, ExprPieces{}; }

// Does [from, to) name a parameter of the template or of the function?
bool PluginParser::mentions(usize from, usize to) {
    for (usize k = from; k < to; ++k) {
        if (toks_[k].kind != Tok::Ident
            || (k
                && (toks_[k - 1].kind == Tok::ColonColon || toks_[k - 1].kind == Tok::Dot
                    || toks_[k - 1].kind == Tok::Arrow)))
            continue;
        for (const TParamDef& p : Plugin::exact_words.of->params)
            if (p.sym == toks_[k].sym) return true;
        if (param_number(toks_[k].sym) >= 0) return true;
    }
    return false;
}
// The number of a parameter of the function, whose list stands before pos_; -1: none.
int PluginParser::param_number(u32 sym) {
    usize open = 0;
    for (usize k = Plugin::exact_words.of->pos; k < pos_ && !open; ++k) {
        if (toks_[k].kind != Tok::LParen) continue;
        const usize c = closer(k);
        const Token& before = toks_[k ? k - 1 : 0];
        const bool list = before.kind != Tok::KwNoexcept
            && !(before.kind == Tok::Ident
                && (before.sym == S_decltype || before.sym == S___attribute__
                    || (before.sym == S_operator && toks_[k + 1].kind == Tok::RParen)));
        if (c >= pos_ && !list) return -1;
        if (list) open = k;
        else k = c;
    }
    if (!open) return -1;
    int n = 0, angle = 0;
    const usize c = min(closer(open), pos_);  // (inside of the list: the parameters before)
    ext().deeper_ = closer(open) >= pos_
        || (Plugin::exact_words.of->trailing_req_pos && pos_ >= Plugin::exact_words.of->trailing_req_pos);
    for (usize k = open + 1; k < c; ++k) {
        const Tok t = toks_[k].kind, next = toks_[k + 1].kind;
        if (t == Tok::Ident && toks_[k].sym == sym && !angle
            && (next == Tok::Comma || next == Tok::RParen || next == Tok::Assign || next == Tok::LBrack)) {
            // A name, or the type of a parameter without one?
            const Tok before = toks_[k - 1].kind;
            const Entry* e = before == Tok::KwConst || before == Tok::KwVolatile ? lookup(sym) : nullptr;
            if (before != Tok::LParen && before != Tok::Comma && before != Tok::ColonColon && before != Tok::KwTypename
                && !(e && e->kind == EntryKind::Type))
                return n;
        }
        if (t == Tok::Ident && next == Tok::Lt) ++angle, ++k;
        else if (angle && (t == Tok::Gt || t == Tok::Shr)) angle = max(0, angle - (t == Tok::Shr ? 2 : 1));
        else if (opens(t)) k = closer(k);
        else if (t == Tok::Comma && !angle) ++n;
    }
    return -1;
}
static String with_number(const char* what, i64 i) { return what + (i ? std::to_string(i - 1) : String()) + "_"; }

ExprPieces PluginParser::read_list(Tok end) {
    ExprPieces r;
    Override gt(ext().no_gt_, false);
    while (!is(end) && !Ftlx::inexact) {
        append_pieces(r, read_ternary());
        if (is(Tok::Ellipsis)) return not_understood();
        if (!accept(Tok::Comma)) break;
    }
    if (!accept(end)) return not_understood();
    return r;
}
// Arguments of a call or conversion after its opening token.
ExprPieces PluginParser::read_primary() {
    ExprPieces r;
    const Token& t = peek();
    if (t.kind == Tok::IntLit || t.kind == Tok::CharLit || t.kind == Tok::KwTrue || t.kind == Tok::KwFalse) {
        Expr* e = primary();
        TArg a;
        if (e->kind != ExprKind::Int || !e->ty->is_integer()) return not_understood();
        a.value = e->ival, a.vty = e->ty;
        GnuSymbol o;
        return gnu_arg(a, o) ? text_piece(o.r) : not_understood();
    }
    if (accept(Tok::KwNullptr)) return text_piece("LDnE");  // (clang: LDn0E)
    if (accept(Tok::LParen)) {
        if (is_type_start(0)) {  // (T)x
            const usize at = pos_;
            Type* to = type_name();
            // ((A<T>::value && ...) begins like one)
            const bool value = toks_[at].kind != Tok::KwTypename && to->kind == TypeKind::Dep && to->dep() && to->dep()->op == DepOp::Member;
            if (!value && accept(Tok::RParen)) {
                r = text_piece("cv");
                r.emplace_back().type = to;
                return append_pieces(r, read_unary()), r;
            }
            pos_ = at;
        }
        Override gt(ext().no_gt_, false);
        r = read_comma();
        return accept(Tok::RParen) ? r : not_understood();
    }
    if (t.kind == Tok::Ident
        && (t.sym == S_static_cast || t.sym == S_const_cast || t.sym == S_reinterpret_cast || t.sym == S_dynamic_cast)
        && peek(1).kind == Tok::Lt) {
        r = text_piece(t.sym == S_static_cast ? "sc"
                : t.sym == S_const_cast       ? "cc"
                : t.sym == S_reinterpret_cast ? "rc"
                                              : "dc");
        pos_ += 2;
        r.emplace_back().type = type_name();
        if (!accept(Tok::Gt) || !accept(Tok::LParen)) return not_understood();
        append_pieces(r, read_list(Tok::RParen));
        return r;
    }
    if (t.kind == Tok::Ident && peek(1).kind != Tok::ColonColon) {
        const u32 sym = t.sym;
        for (usize i = 0; i < Plugin::exact_words.of->params.size(); ++i)
            if (const TParamDef& p = Plugin::exact_words.of->params[i]; p.sym == sym && !p.is_type && !p.is_template)
                return p.is_pack ? not_understood() : (next(), text_piece(with_number("T", i64(i))));
        if (const int n = param_number(sym); n >= 0)
            return next(), text_piece(with_number(ext().deeper_ ? "fL0p" : "fp", n));
    }
    if (const usize at = t.kind == Tok::Ident ? past_qualifier_ids(pos_) : 0;
        at && toks_[at].kind == Tok::Ident && is_concept_sym(toks_[at].sym))
        return read_concept(false);
    // name(...) and ns::name<...>(...): of a function
    usize k = 0;
    while (peek(k).kind == Tok::Ident && peek(k + 1).kind == Tok::ColonColon) k += 2;
    if (is_ident(S_requires) || is_ident(S_decltype) || is_ident(S_operator) || is_ident(S_new) || is_ident(S_delete)
        || is_ident(S_throw) || (is(Tok::Ident) && interner().name(peek().sym).starts_with("__")))
        return not_understood();
    const Entry* e = lookup(peek().sym);
    const bool in_std = k == 2 && t.sym == S_std;
    // An enumerator
    if (peek(k).kind == Tok::Ident && peek(k + 1).kind != Tok::LParen && peek(k + 1).kind != Tok::Lt
        && (k || (e && e->kind == EntryKind::EnumConst))) {
        const usize at = pos_;
        Expr* c = nullptr;
        if (softly([&] { return c = primary(), pos_ == at + k + 1; }, true) && c->kind == ExprKind::Int && !c->vph()
            && c->ty->is_enum) {
            TArg a;
            a.value = c->ival, a.vty = c->ty;
            auto& p = r.emplace_back();
            p.args.push_back(a);
            return pos_ = at + k + 1, r;
        }
        pos_ = at;
    }
    // Through a namespace g++ writes the function's name alone (clang writes the namespace).
    if (k && (peek(k + 1).kind == Tok::LParen || peek(k + 1).kind == Tok::Lt)) {
        u32 ns = 0;
        bool found = true;
        for (usize j = 0; j < k; j += 2) {
            const Entry* n = j ? lookup_in(ns, peek(j).sym, false) : lookup(peek(j).sym);
            found &= n && n->kind == EntryKind::Namespace;
            if (found) ns = u32(n->value);
        }
        e = found ? lookup_in(ns, peek(k).sym, false) : nullptr;
        if (!e && !in_std && peek(k + 1).kind == Tok::LParen) return not_understood();
    }
    if (peek(k).kind == Tok::Ident
        && ((in_std && interner().name(peek(2).sym) == "declval")
            || ((!k || e) && (!e || e->kind == EntryKind::Func
                         || (e->kind == EntryKind::Template && !static_cast<TemplateDef*>(e->p)->is_class))))) {
        String of;
        if (Ftlx::apple && k && e && e->kind == EntryKind::Func && !static_cast<Func*>(e->p)->next_overload) {
            const String one = gnu_symbol(static_cast<Func*>(e->p));  // (the one it can be)
            return pos_ += k + 1, one.starts_with("_Z") ? text_piece("L" + one + "E") : not_understood();
        }
        for (usize j = 0; j < k && Ftlx::apple; j += 2) of += (j ? "" : "sr") + sized_name(interner().name(peek(j).sym));
        r = text_piece(of + (of.empty() ? "" : "E") + sized_name(interner().name(peek(k).sym)));
        pos_ += k + 1;
        const bool with = is(Tok::Lt);
        if (with) {
            auto& p = r.emplace_back();
            p.args = parse_template_arg_list(nullptr), p.with = true;
        }
        return with || is(Tok::LParen) ? r : not_understood();  // (without a call: a variable template's value)
    }
    const usize at = pos_;
    const bool named = accept(Tok::KwTypename);
    if (!named && !is_type_start(0)) return not_understood();
    Type* of = !named && is(Tok::Ident) ? named_type() : decl_spec().ty;
    if (!of) return not_understood();
    if (const DepNode* n = of->kind == TypeKind::Dep && !named ? of->dep() : nullptr;
        n && n->op == DepOp::Member) {  // T::value
        if (Ftlx::apple && !mentions(at, at + 1)) return read_member_of(at);
        r = text_piece("sr");
        r.emplace_back().type = n->qual;
        r.emplace_back().text = sized_name(interner().name(n->sym));
        return r;
    }
    const bool braces = is(Tok::LBrace);
    if (!braces && !is(Tok::LParen)) return not_understood();
    next();
    r = text_piece(braces ? "tl" : "cv");
    r.emplace_back().type = of;
    int n = 0;
    ExprPieces args;
    Override gt(ext().no_gt_, false);
    for (const Tok end = braces ? Tok::RBrace : Tok::RParen; !accept(end); ++n) {
        if (Ftlx::inexact || (n && !accept(Tok::Comma))) return not_understood();
        append_pieces(args, read_ternary());
    }
    if (!braces && n != 1) r.emplace_back().text = "_";
    append_pieces(r, std::move(args));
    if (braces || n != 1) r.emplace_back().text = "E";
    return r;
}
// q::Is<T>::value from AT to pos_, as clang has it: the names as they are written there, none of them shortened.
ExprPieces PluginParser::read_member_of(usize at) {
    const usize end = exchange(pos_, at);
    ExprPieces r = text_piece("sr");
    while (is(Tok::Ident)) {
        const String name = sized_name(interner().name(next().sym));
        if (pos_ == end) return r.emplace_back().text = "E" + name, r;
        r.emplace_back().text = name;
        if (is(Tok::Lt)) {
            auto& p = r.emplace_back();
            p.args = parse_template_arg_list(nullptr), p.with = true;
        }
        if (!accept(Tok::ColonColon)) break;
    }
    return not_understood();
}
ExprPieces PluginParser::read_postfix() {
    ExprPieces r = read_primary();
    while (!Ftlx::inexact) {
        ExprPieces whole;
        if (accept(Tok::LParen)) {
            whole = text_piece("cl");
            append_pieces(whole, std::move(r));
            append_pieces(whole, read_list(Tok::RParen));
            whole.emplace_back().text = "E";
        } else if (accept(Tok::LBrack)) {
            whole = text_piece("ix");
            append_pieces(whole, std::move(r));
            append_pieces(whole, read_list(Tok::RBrack));
        } else if (is(Tok::PlusPlus) || is(Tok::MinusMinus)) {
            whole = text_piece(next().kind == Tok::PlusPlus ? "pp" : "mm");
            append_pieces(whole, std::move(r));
        } else if (is(Tok::Dot) || is(Tok::Arrow)) {
            const bool tmpl = peek().suffix & SufTemplateNext;
            whole = text_piece(next().kind == Tok::Dot ? "dt" : "pt");
            if (!is(Tok::Ident) || (peek(1).kind == Tok::Lt) != tmpl || peek().sym == S_operator)
                return not_understood();
            append_pieces(whole, std::move(r));
            whole.emplace_back().text = sized_name(interner().name(next().sym));
            if (tmpl) {
                auto& p = whole.emplace_back();
                p.args = parse_template_arg_list(nullptr), p.with = true;
            }
        } else {
            return r;
        }
        r = std::move(whole);
    }
    return r;
}
ExprPieces PluginParser::read_unary() {
    static const struct {
        Tok t;
        const char* code;
    } ops[] = {{Tok::Plus, "ps"}, {Tok::Minus, "ng"}, {Tok::Star, "de"}, {Tok::Amp, "ad"}, {Tok::Tilde, "co"},
        {Tok::Bang, "nt"}, {Tok::PlusPlus, "pp_"}, {Tok::MinusMinus, "mm_"}};
    if (is(Tok::Minus) && peek(1).kind == Tok::IntLit && !Ftlx::apple) {  // (g++ makes -1 one number, clang doesn't)
        next();
        Expr* e = primary();
        if (e->kind != ExprKind::Int) return not_understood();
        TArg a;
        a.value = -e->ival, a.vty = e->ty;
        GnuSymbol o;
        return gnu_arg(a, o) ? text_piece(o.r) : not_understood();
    }
    for (const auto& x : ops)
        if (accept(x.t)) {
            ExprPieces r = text_piece(Ftlx::apple ? String(x.code).substr(0, 2) : x.code);  // (clang: no _ in pp_)
            return append_pieces(r, read_unary()), r;
        }
    if (is(Tok::KwNoexcept)) {
        next();
        if (!accept(Tok::LParen)) return not_understood();
        ExprPieces r = text_piece("nx");
        return append_pieces(r, read_list(Tok::RParen)), r;
    }
    const bool size = is(Tok::KwSizeof);
    if (!size && !is_ident(S_alignof)) return read_postfix();
    next();
    if (accept(Tok::Ellipsis)) {
        if (!accept(Tok::LParen) || !is(Tok::Ident)) return not_understood();
        const u32 sym = next().sym;
        for (usize i = 0; i < Plugin::exact_words.of->params.size(); ++i) {
            if (Plugin::exact_words.of->params[i].sym != sym) continue;
            ExprPieces r = text_piece("sZ");
            if (Plugin::exact_words.of->params[i].is_type) r.emplace_back().type = tparam_type(i);
            else r.emplace_back().text = with_number("T", i64(i));
            return accept(Tok::RParen) ? r : not_understood();
        }
        return not_understood();
    }
    if (is(Tok::LParen) && is_type_start(1)) {
        const bool known = !mentions(pos_ + 1, closer(pos_));
        next();
        ExprPieces r = text_piece(size ? "st" : "at");
        Type* const of = r.emplace_back().type = type_name();
        if (Ftlx::apple && known && size && of->size)  // (clang writes the number)
            r = text_piece("Lm" + std::to_string(of->size) + "E");
        return accept(Tok::RParen) ? r : not_understood();
    }
    if (!size) return not_understood();
    ExprPieces r = text_piece("sz");
    return append_pieces(r, read_unary()), r;
}
ExprPieces PluginParser::read_binary(int least) {
    static const struct { Tok t; int prec; const char* code;
    } ops[] = {{Tok::PipePipe, 1, "oo"}, {Tok::AmpAmp, 2, "aa"}, {Tok::Pipe, 3, "or"}, {Tok::Caret, 4, "eo"},
        {Tok::Amp, 5, "an"}, {Tok::EqEq, 6, "eq"}, {Tok::Ne, 6, "ne"}, {Tok::Lt, 7, "lt"}, {Tok::Gt, 7, "gt"},
        {Tok::Le, 7, "le"}, {Tok::Ge, 7, "ge"}, {Tok::Shl, 9, "ls"}, {Tok::Shr, 9, "rs"}, {Tok::Plus, 10, "pl"},
        {Tok::Minus, 10, "mi"}, {Tok::Star, 11, "ml"}, {Tok::Slash, 11, "dv"}, {Tok::Percent, 11, "rm"}};
    ExprPieces r = read_unary();
    for (bool more = true; more && !Ftlx::inexact;) {
        more = false;
        for (const auto& x : ops) {
            if (!is(x.t) || x.prec < least || (ext().no_gt_ && (x.t == Tok::Gt || x.t == Tok::Shr))) continue;
            next();
            ExprPieces whole = text_piece(x.code);
            append_pieces(whole, std::move(r));
            append_pieces(whole, read_binary(x.prec + 1));
            r = std::move(whole), more = true;
            break;
        }
    }
    return r;
}
ExprPieces PluginParser::read_ternary() {
    ExprPieces c = read_binary(1);
    static const struct {
        Tok t;
        const char* code;
    } assigns[] = {{Tok::Assign, "aS"}, {Tok::PlusEq, "pL"}, {Tok::MinusEq, "mI"}, {Tok::StarEq, "mL"},
        {Tok::SlashEq, "dV"}, {Tok::PercentEq, "rM"}, {Tok::AmpEq, "aN"}, {Tok::PipeEq, "oR"}, {Tok::CaretEq, "eO"},
        {Tok::ShlEq, "lS"}, {Tok::ShrEq, "rS"}};
    for (const auto& x : assigns)
        if (accept(x.t)) {
            ExprPieces r = text_piece(x.code);
            append_pieces(r, std::move(c));
            return append_pieces(r, read_ternary()), r;
        }
    if (!accept(Tok::Question)) return c;
    ExprPieces r = text_piece("qu");
    append_pieces(r, std::move(c));
    append_pieces(r, read_ternary());
    if (!accept(Tok::Colon)) return not_understood();
    return append_pieces(r, read_ternary()), r;
}
ExprPieces PluginParser::read_comma() {
    ExprPieces r = read_ternary();
    while (!Ftlx::inexact && accept(Tok::Comma)) {
        ExprPieces whole = text_piece("cm");
        append_pieces(whole, std::move(r));
        append_pieces(whole, read_ternary());
        r = std::move(whole);
    }
    return r;
}
// Concept<args>: in an expression all of its arguments and g++ leaves out its namespace, before a template parameter
// without the first.
ExprPieces PluginParser::read_concept(bool of_param) {
    const usize at = past_qualifier_ids(pos_);
    ConceptDef* cd =
        toks_[at].kind == Tok::Ident && is_concept_sym(toks_[at].sym) ? constraint_concept_at(pos_, at) : nullptr;
    if (!cd) return not_understood();
    pos_ = at + 1;
    ExprPieces r;
    if (of_param && cd->ns) r.emplace_back().ns = cd->ns;
    r.emplace_back().text = sized_name(interner().name(cd->td->name)) + (of_param && cd->ns ? "E" : "");
    if (is(Tok::Lt)) {
        auto& p = r.emplace_back();
        p.args = parse_template_arg_list(of_param ? nullptr : cd->td), p.with = true;
    } else if (!of_param) {
        return not_understood();
    }
    return r;
}
// The type at pos_, a name with its arguments and members, and nothing behind it (in "requires Is<T>::value int f()"
// the int is the function's).
Type* PluginParser::named_type() {
    usize k = pos_;
    for (;;) {
        if (toks_[k].kind != Tok::Ident) return nullptr;
        if (toks_[++k].kind == Tok::Lt) {
            int angle = 0;
            for (;; ++k) {
                const Tok t = toks_[k].kind;
                if (t == Tok::Eof || t == Tok::Semi) return nullptr;
                if (opens(t)) k = closer(k);
                else if (t == Tok::Lt) ++angle;
                else if (t == Tok::Gt || t == Tok::Shr) angle -= t == Tok::Shr ? 2 : 1;
                if (angle <= 0) break;
            }
            if (angle < 0) return nullptr;
            ++k;
        }
        if (toks_[k].kind != Tok::ColonColon) break;
        ++k;
    }
    if (split_pos_ >= pos_ && split_pos_ <= k) return nullptr;
    Token end = toks_[k];
    end.kind = Tok::Semi;
    Type* t;
    {
        Override split(split_pos_, k);
        const Token was = exchange(gt_tok_, end);
        peek_lim_ = 0;
        t = decl_spec().ty;
        gt_tok_ = was;
    }
    peek_lim_ = 0;
    return pos_ == k ? t : nullptr;
}

i64 PluginParser::keep_expr(ExprPieces&& s) {
    ext().exprs_.push_back(std::move(s));
    return expr_base - i64(ext().exprs_.size() - 1);
}
// Outside of the declaration (in an alias or a default argument) the names are other ones: an expression with names
// isn't read there.
bool PluginParser::not_in_declaration(usize to) {
    if (pos_ >= ext().first_ && pos_ < ext().last_) return false;
    for (usize k = pos_; k < to; ++k) Ftlx::inexact |= toks_[k].kind == Tok::Ident;
    return true;
}
// The hooks. An array's size, from pos_ to its bracket.
bool PluginParser::note_size(i64& n) {
    const usize end = closer(pos_ - 1);
    // FTLC's mark for a count it doesn't know, too.
    if (end == pos_ + 1 && toks_[pos_].kind == Tok::IntLit && primary()->ival == 1)
        return n = keep_expr(text_piece("1")), true;
    pos_ = min(pos_, end - 1);
    if (not_in_declaration(end) || end == pos_ + 1 || !mentions(pos_, end)) return false;
    Override gt(ext().no_gt_, false);
    n = keep_expr(read_ternary());
    if (pos_ != end) Ftlx::inexact = true;
    pos_ = end;
    return true;
}
// A template argument that is a computed value.
bool PluginParser::note_value(Vec<TArg>& v, bool type_param) {
    if (type_param) return false;
    usize k = pos_;
    for (int angle = 0; toks_[k].kind != Tok::Semi && toks_[k].kind != Tok::Eof; ++k) {
        const Tok t = toks_[k].kind;
        if (!angle && (t == Tok::Comma || t == Tok::Gt || t == Tok::Shr)) break;
        if (opens(t)) k = closer(k);
        else if (t == Tok::Lt && k && toks_[k - 1].kind == Tok::Ident) ++angle;
        else if (angle && (t == Tok::Gt || t == Tok::Shr)) angle = max(0, angle - (t == Tok::Shr ? 2 : 1));
    }
    if (k <= pos_ + 1 || not_in_declaration(k) || !mentions(pos_, k)) return false;
    if (toks_[k - 1].kind == Tok::Ellipsis) return Ftlx::inexact |= k > pos_ + 2, false;
    Override gt(ext().no_gt_, true);
    TArg a;
    a.value = keep_expr(read_ternary()), a.vph = 1;
    if (!is(Tok::Comma) && !is(Tok::Gt) && !is(Tok::Shr)) Ftlx::inexact = true;
    return v.push_back(a), true;
}
// decltype(...), at its name.
Type* PluginParser::note_decltype() {
    next();
    const usize end = closer(pos_);
    next();
    if (not_in_declaration(end) || !mentions(pos_, end)) Ftlx::inexact = true;
    Override gt(ext().no_gt_, false);
    const bool parens = is(Tok::LParen) && closer(pos_) + 1 == end;
    ExprPieces s = text_piece("DT"), of = read_comma();
    // A name or a member without parentheses around it is written Dt, all else DT.
    const String first = of.empty() ? String() : of[0].text;
    if (!parens
        && (first == "dt" || first == "pt" || first == "sr" || first.starts_with("fp") || first.starts_with("fL")
            || first.starts_with("T")))
        s[0].text = "Dt";
    append_pieces(s, std::move(of));
    s.emplace_back().text = "E";
    if (pos_ != end) Ftlx::inexact = true;
    pos_ = end + 1;
    Ftlx::inexact |= is(Tok::ColonColon);
    Type* t = dep_type();
    t->count = keep_expr(std::move(s));
    return t;
}
// auto and decltype(auto) as the return type, before the function's name.
Type* PluginParser::note_auto(const Type* declared, u8 cv, bool decltype_auto) {
    for (usize k = Plugin::exact_words.of->pos; k < pos_; ++k)
        Ftlx::inexact |= toks_[k].kind == Tok::Ident && is_concept_sym(toks_[k].sym);
    Type* t = dep_type();
    t->count = keep_expr(text_piece(decltype_auto ? "Dc" : "Da"));
    return Types::qual(t, u8(declared->cv | cv));
}
// The constraints, while the parameters still have their names.
void PluginParser::note_constraints(TemplateDef* td) {
    TemplateSignature& s = ext().signatures_[td];
    if (Ftlx::apple) return;  // (Apple's clang writes none of them)
    Override at(pos_, pos_);
    Override gt(ext().no_gt_, false);
    s.of_param.assign(td->params.size(), 0);
    const bool nested = td->owner || td->ns;  // g++ writes neither these nor the head's there (clang does)
    for (usize i = 0; i < td->params.size() && !nested; ++i) {
        const TParamDef& p = td->params[i];
        ExprPieces w = text_piece(p.is_pack ? "Tp" : "");
        if (!p.is_type && !p.is_template && p.type_pos) {
            pos_ = p.type_pos;
            while (accept(Tok::KwConst)) {}
            const bool of_expr = is_ident(S_decltype) && peek(2).kind == Tok::KwAuto;
            if (!of_expr && !is(Tok::KwAuto)) continue;
            pos_ += of_expr ? 4 : 1;
            if (is(Tok::Star) || is(Tok::Amp) || is(Tok::AmpAmp) || is(Tok::KwConst)) Ftlx::inexact = true;
            w.emplace_back().text = p.constraint_pos ? "TnDk" : of_expr ? "TnDc" : "TnDa";
        } else if (p.constraint_pos) {
            w.emplace_back().text = "Tk";
        } else {
            continue;
        }
        if (p.constraint_pos) pos_ = p.constraint_pos, append_pieces(w, read_concept(true));
        s.of_param[i] = keep_expr(std::move(w));
    }
    if (td->head_req_pos && !nested) pos_ = td->head_req_pos, s.head = keep_expr(read_ternary());
    if (td->trailing_req_pos) pos_ = td->trailing_req_pos, s.trailing = keep_expr(read_ternary());
}

const PluginParser::TemplateSignature* PluginParser::template_signature(TemplateDef* td) {
    auto [it, fresh] = ext().signatures_.try_emplace(td);
    if (fresh) {
        const auto dflt = td->pattern_defaults;
        Type* const was = td->pattern;
        td->pattern = nullptr;
        Override naming(Plugin::exact_words.on, true);
        Override of(Plugin::exact_words.of, td);
        Ftlx::inexact = false;
        ext().first_ = td->head_req_pos ? min<usize>(td->head_req_pos, td->pos) : td->pos;
        for (const TParamDef& p : td->params)
            if (p.constraint_pos) ext().first_ = min<usize>(ext().first_, p.constraint_pos);
        for (ext().last_ = td->pos;; ++ext().last_) {
            const Token& t = toks_[ext().last_];
            if (t.kind == Tok::LBrace || t.kind == Tok::LazyBody || t.kind == Tok::Semi || t.kind == Tok::Eof) break;
            if (t.kind == Tok::Arrow && toks_[ext().last_ - 1].kind != Tok::Ident)  // (a deduced type after the arrow)
                for (usize k = ext().last_ + 1; k < ext().last_ + 5 && toks_[k].kind != Tok::LBrace
                    && toks_[k].kind != Tok::LazyBody && toks_[k].kind != Tok::Eof;
                    ++k)
                    Ftlx::inexact |= toks_[k].kind == Tok::KwAuto;
            if (opens(t.kind)) ext().last_ = closer(ext().last_);
        }
        const bool ok = softly([&] { return build_pattern(td), td->pattern != nullptr; }, true);
        TemplateSignature& s = ext().signatures_[td];
        if (ok && !Ftlx::inexact && td->pattern->kind == TypeKind::Func) s.type = td->pattern;
        td->pattern = was, td->pattern_defaults = dflt;
    }
    const TemplateSignature& s = ext().signatures_[td];
    return s.type ? &s : nullptr;
}
bool PluginParser::gnu_expr(i64 id, GnuSymbol& o) {
    for (const ExprPiece& p : ext().exprs_[usize(expr_base - id)]) {
        if (p.ns && (o.r += 'N', !gnu_ns(p.ns, o))) return false;
        o.r += p.text;
        if (p.type && !gnu_symbol_type(p.type, o)) return false;
        if (p.with ? !gnu_args(p.args, o) : !p.args.empty() && !gnu_arg(p.args[0], o)) return false;
    }
    return true;
}
// The same as a key: written without what came before.
String PluginParser::expr_key(i64 id) {
    GnuSymbol o;
    return gnu_expr(id, o) ? o.r : "?" + std::to_string(id);
}

}
}
