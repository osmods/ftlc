// ftlc-ext: -stdlib=libstdc++, part of the preprocessor (src/front/preprocess.cpp). Upstream has the macros of its headers from the start.
// Here the headers are g++'s and the system's and define their own: only what g++ predefines stays, and __cplusplus is the standard asked for.
void ftlx_gnu_macros() {
    UnorderedSet<StringView> words;  // and, or, not, ...
    for (StringView line : split(alt_token_macros, '\n')) words.insert(line.substr(0, line.find(' ')));
    Vec<u32> gone;
    macros.for_each_name([&](u32 sym) {
        const StringView n = interner().name(sym);
        const bool feature = n.starts_with("__cpp_") && n != "__cpp_rtti" && n != "__cpp_exceptions";
        const bool later = n.starts_with("__STDCPP_") && n.ends_with("_T__") && Ftlx::cxx_standard && Ftlx::cxx_standard < 202302;  // std::float16_t and so on
        if (n.starts_with("__") ? feature || later : sym != kw_marker && n != "_LP64" && !words.contains(n)) gone.push_back(sym);
    });
    for (u32 sym : gone) macros.erase(sym);
    if (Ftlx::cxx_standard) int_macro("__cplusplus", Ftlx::cxx_standard, true);
    // The features as g++ has them: its library takes the way it takes there.
    static constexpr struct { const char* name; i64 by_standard[6]; } features[] = {
#include "ftlx/stdcxx/gnu_std_features.inc"
    };
    const i64 s = Ftlx::cxx_standard ? Ftlx::cxx_standard : lex_options.cxx26 ? 202400 : 202302;
    const usize column = s <= 201103 ? 0 : s <= 201402 ? 1 : s <= 201703 ? 2 : s <= 202002 ? 3 : s <= 202302 ? 4 : 5;
    for (const auto& f : features)
        if (f.by_standard[column]) int_macro(f.name, f.by_standard[column], true);
    if (column >= 3) text_macros("__CHAR8_TYPE__ unsigned char\n");
}
