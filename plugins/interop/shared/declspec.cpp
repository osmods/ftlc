#pragma once
// Microsoft's words in declarations become those that FTLC knows, before the program is parsed: __declspec(align(8)) is
// __attribute__((aligned(8))), __int64 is long long. As with other linkers for Windows, a DLL with a dllexport exports only
// what has one.

namespace Ftl {
namespace {
void microsoft_words(LexResult& lx, usize from) {
    static const u32 declspec = interner().intern("__declspec"), attribute = interner().intern("__attribute__"),
                     visibility = interner().intern("visibility");
    struct Word { const char *name, *attribute; };
    static constexpr Word words[] = {{"align", "aligned"}, {"noreturn", "noreturn"}, {"noinline", "noinline"}, {"deprecated", "deprecated"},
        {"selectany", "weak"}, {"nothrow", ""}, {"restrict", ""}, {"allocator", ""}, {"noalias", ""}, {"novtable", ""}};
    static const UnorderedSet<u32> nothing = [] {
        UnorderedSet<u32> r;
        for (const char* n : {"__cdecl", "_cdecl", "__stdcall", "_stdcall", "__fastcall", "__ptr64", "__unaligned", "__w64"}) r.insert(interner().intern(n));
        return r;
    }();
    static const u32 int64 = interner().intern("__int64"), int32 = interner().intern("__int32"), int16 = interner().intern("__int16"),
                     int8 = interner().intern("__int8"), forced = interner().intern("__forceinline");
    static const u32 wide = interner().intern("wchar_t");
    Vec<Token>& t = lx.tokens;
    // <stddef.h>'s wchar_t is FTLC's. (Not if the program has a typedef of its own.)
    bool own_wide = !Plugin::short_wchar();
    for (usize k = from + 1; k + 1 < t.size(); ++k)
        own_wide |= t[k].kind == Tok::Ident && t[k].sym == wide && t[k + 1].kind == Tok::Semi && t[k - 1].kind != Tok::Star && t[k - 1].kind != Tok::LParen;
    if (none_of(t.begin() + isize(from), t.end(), [&](const Token& x) {
            return x.kind == Tok::Ident && (x.sym == declspec || x.sym == forced || (x.sym == wide && !own_wide) || (x.sym >= int64 && x.sym <= int8) || nothing.contains(x.sym));
        }))
        return;
    Vec<Token> out;
    auto put = [&](const Token& at, Tok kind, u32 sym = 0) {
        Token x = at;
        x.kind = kind, x.suffix = 0, x.spelling = 0, x.ival = 0;
        if (kind == Tok::Ident || sym) x.sym = sym;
        out.push_back(x);
    };
    for (usize k = from; k < t.size(); ++k) {
        const Token& x = t[k];
        if (x.kind != Tok::Ident) { out.push_back(x); continue; }
        if (nothing.contains(x.sym)) continue;
        if (x.sym == int64) { put(x, Tok::KwLong), put(x, Tok::KwLong); continue; }
        if (x.sym == int32) { put(x, Tok::KwInt); continue; }
        if (x.sym == int16) { put(x, Tok::KwShort); continue; }
        if (x.sym == int8) { put(x, Tok::KwChar); continue; }
        if (x.sym == forced) { put(x, Tok::KwInline); continue; }
        if (x.sym == wide && !own_wide) { put(x, Tok::KwUnsigned), put(x, Tok::KwShort); continue; }
        if (x.sym != declspec || k + 1 >= t.size() || t[k + 1].kind != Tok::LParen) { out.push_back(x); continue; }
        Optional<Token> imported;
        const Tok before = out.empty() ? Tok::Semi : out.back().kind;
        for (k += 2; k < t.size() && t[k].kind != Tok::RParen; ++k) {
            if (t[k].kind == Tok::Comma) continue;
            const StringView name = t[k].kind == Tok::Ident ? interner().name(t[k].sym) : StringView();
            const Token at = t[k];
            usize end = k + 1;  // behind its own ( )
            if (end < t.size() && t[end].kind == Tok::LParen)
                for (int depth = 0; end < t.size();)
                    if (depth += t[end].kind == Tok::LParen ? 1 : t[end].kind == Tok::RParen ? -1 : 0; ++end, !depth) break;
            auto attribute_of = [&](u32 word) {
                put(at, Tok::Ident, attribute), put(at, Tok::LParen), put(at, Tok::LParen), put(at, Tok::Ident, word);
            };
            auto closed = [&] { put(at, Tok::RParen), put(at, Tok::RParen); };
            if (name == "dllexport" || name == "dllimport") {
                Ftlx::dyn.hidden_default |= name == "dllexport";
                attribute_of(visibility), put(at, Tok::LParen), put(at, Tok::StrLit);
                lx.strings.emplace_back(name == "dllexport" ? "default" : "import"), out.back().str = u32(lx.strings.size() - 1);
                put(at, Tok::RParen), closed();
            } else if (name == "thread") {
                put(at, Tok::Ident, interner().intern("__thread"));
            } else {
                const auto* w = std::ranges::find_if(words, [&](const Word& c) { return name == c.name; });
                if (w == std::end(words)) fatal(at.loc(), "__declspec({}) is not supported", name);
                if (*w->attribute) {
                    attribute_of(interner().intern(w->attribute));
                    out.insert(out.end(), t.begin() + isize(k + 1), t.begin() + isize(end)), closed();
                }
            }
            if (name == "dllimport") imported = at;
            k = end - 1;
        }
        // (a variable with dllimport is only declared)
        const bool is_extern = before == Tok::KwExtern, in_class = before == Tok::KwClass || before == Tok::KwStruct;
        if (imported && !is_extern && !in_class && k + 1 < t.size() && t[k + 1].kind != Tok::KwExtern) put(*imported, Tok::KwExtern);
    }
    t.resize(from);
    t.insert(t.end(), out.begin(), out.end());
    lx.marks.words = LexResult::WordsAll;
}
}
}
