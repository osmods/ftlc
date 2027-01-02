// -stdlib=libstdc++, the predefined macros. FTLC has the macros of its headers from the start.
// Here the headers are g++'s and the system's and define their own: only what g++ predefines stays, and __cplusplus is
// the standard asked for.
namespace Ftl {
namespace {

void gnu_macros(Preprocessor& pp) {
    UnorderedSet<StringView> words;  // and, or, not, ...
    for (StringView line : split(Preprocessor::alt_token_macros, '\n')) words.insert(line.substr(0, line.find(' ')));
    Vec<u32> gone;
    pp.macros.for_each_name([&](u32 sym) {
        const StringView n = interner().name(sym);
        const bool feature = n.starts_with("__cpp_") && n != "__cpp_rtti" && n != "__cpp_exceptions";
        const bool later = n.starts_with("__STDCPP_") && n.ends_with("_T__") && Ftlx::cxx_standard
            && Ftlx::cxx_standard < 202302;  // std::float16_t and so on
        if (n.starts_with("__") ? feature || later : sym != pp.kw_marker && n != "_LP64" && !words.contains(n))
            gone.push_back(sym);
    });
    for (u32 sym : gone) pp.macros.erase(sym);
    if (Ftlx::cxx_standard) pp.int_macro("__cplusplus", Ftlx::cxx_standard, true);
    // The features as g++ has them: its library takes the way it takes there.
    static constexpr struct { const char* name; i64 by_standard[6]; } features[] = {
#include "interop/library/features.inc"
    };
    const i64 s = Ftlx::cxx_standard ? Ftlx::cxx_standard : lex_options.cxx26 ? 202400 : 202302;
    const usize column = s <= 201103 ? 0 : s <= 201402 ? 1 : s <= 201703 ? 2 : s <= 202002 ? 3 : s <= 202302 ? 4 : 5;
    for (const auto& f : features)
        if (f.by_standard[column]) pp.int_macro(f.name, f.by_standard[column], true);
    if (column >= 3) pp.text_macros("__CHAR8_TYPE__ unsigned char\n");
    // libc++ calls them whatever the compiler says it has; they are the operators, which a compiler may leave out.
    // And the layout of std::string that the system's library has: the header chooses it only for clang.
    if (Ftlx::apple)
        pp.text_macros("__builtin_operator_new ::operator new\n__builtin_operator_delete ::operator delete\n"
                       "_LIBCPP_ABI_ALTERNATE_STRING_LAYOUT\n");
    // ARM64: _Float128 by the functions for it, as on x86-64, as long double isn't the same here.
    if (Ftlx::arm64 && !Ftlx::apple) pp.text_macros("_GLIBCXX_HAVE_FLOAT128_MATH 1\n");
}

}
}
