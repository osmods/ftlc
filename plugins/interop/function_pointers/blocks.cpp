#pragma once
// Apple's blocks, as types: its headers declare functions that take some. A pointer to a block, 'void (^name)(int)', is a
// pointer to a class of its own for each type of function. So it is as large as it should be and can be null, no pointer
// to a function converts to it, and a call through it is an error.
#include "interop/parser.h"

namespace Ftl {
namespace {

constexpr u8 block_star = 1;  // Token::suffix of the '*' that stands for a '^'

void PluginParser::blocks(LexResult& lx, usize from) {
    Vec<Token>& t = lx.tokens;
    const auto after_group = [&](usize k) {  // k: at a '('
        int depth = 0;
        do depth += t[k].kind == Tok::LParen ? 1 : t[k].kind == Tok::RParen ? -1 : 0;
        while (++k < t.size() && depth > 0);
        return k;
    };
    for (usize k = from; k + 2 < t.size(); ++k) {
        if (t[k].kind != Tok::Caret) continue;
        if (t[k + 1].kind == Tok::LBrace) fatal(t[k].loc(), "the code of a block: FTLC's interop plugin knows only the types of blocks");
        if (k == from || t[k - 1].kind != Tok::LParen) continue;
        // A declaration: behind '(^' and a name follows ')', an array's size, or another such pointer. Else it is a block.
        usize n = k + 1;
        while (n + 1 < t.size() && (t[n].kind == Tok::Ident || t[n].kind == Tok::KwConst || t[n].kind == Tok::KwVolatile)) {
            const bool attribute = t[n].kind == Tok::Ident && interner().name(t[n].sym).starts_with("__attribute");
            n = attribute && t[n + 1].kind == Tok::LParen ? after_group(n + 1) : n + 1;
        }
        if (n + 1 < t.size() && (t[n].kind == Tok::RParen || t[n].kind == Tok::LBrack
                || (t[n].kind == Tok::LParen && (t[n + 1].kind == Tok::Caret || t[n + 1].kind == Tok::Star))))
            t[k].kind = Tok::Star, t[k].suffix = block_star;
    }
}

Type* PluginParser::block_pointer(Type* to) {
    if (to->kind != TypeKind::Func) fatal(toks_[pos_ - 1].loc(), "a block has the type of a function, not '{}'", Types::display(to));
    Type*& t = ext().blocks_[type_key(to)];
    if (!t) {
        StructDef* sd = arena().make<StructDef>();
        sd->name = interner().intern("block of " + String(Types::display(to)));
        t = arena().make<Type>();
        t->kind = TypeKind::Struct, t->sd = sd;
        ext().block_functions_[sd] = to;
    }
    return ptr(t);
}
}
}
