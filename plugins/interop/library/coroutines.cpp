// g++'s coroutine handles on FTLC's coroutines. A handle's address is that of two words in front of the promise: the functions that
// resume (null: it is done) and destroy. So FTLC's coroutine gets a promise that has them in front of the program's.
// This is in front of every file with coroutines. "std" is FTLC's here. FTLC writes __ftl_co_run for a coroutine and
// __ftl_co_suspend_on for co_await, and takes these instead of its library's, as the program's own functions come first.
// (static: other files' coroutines need their own copy, as the state of FTLC's coroutines is each file's own.)
namespace Ftl {
namespace {
constexpr const char gnu_coroutines[] = R"(
template <unsigned long N> static void __ftlx_co_resume(void* w) {
  __ftl_co_resume((char*)w - N, 0);
  if (__ftl_co_escaped) std::__ftl_co_rethrow((char*)w - N);
}
template <unsigned long N> static void __ftlx_co_destroy(void* w) { __ftl_co_destroy((char*)w - N); }
template <class T> struct __ftlx_co_plain { using type = T; };
template <class T> struct __ftlx_co_plain<T&> { using type = T; };
template <class T> struct __ftlx_co_plain<T&&> { using type = T; };
// What FTLC goes on with after an await_suspend that returned the handle n: its own coroutine, or none.
struct __ftlx_co_next {
  void* n;
  void* address() const {
    if (!n) return nullptr;
    if (*(void**)n == (void*)&__ftlx_co_resume<sizeof(__ftl_co_hdr)>) return (char*)n - sizeof(__ftl_co_hdr);
    (*(void (**)(void*))n)(n);
    return nullptr;
  }
};
// The program's awaiter a, for FTLC: its await_suspend gets the handle w and gives one of g++'s.
template <class P, class A> struct __ftlx_co_awaiter {
  A& a;
  void* w;
  bool await_ready() { return a.await_ready(); }
  decltype(auto) await_resume() { return a.await_resume(); }
  auto await_suspend(auto) {
    using H = typename __ftlx_co_plain<decltype(__builtin_ftl_std_handle(P))>::type;
    auto h = H::from_address(w);
    using S = decltype(a.await_suspend(h));
    if constexpr (__is_same(S, void) || __is_same(S, bool)) return a.await_suspend(h);
    else return __ftlx_co_next{a.await_suspend(h).address()};
  }
};
// The same for what initial_suspend and final_suspend return, which it holds.
template <class P, class E> struct __ftlx_co_holder {
  E e;
  decltype(std::__ftl_co_op(static_cast<E&&>(e))) a;
  __ftlx_co_awaiter<P, typename __ftlx_co_plain<decltype(a)>::type> by;
  template <class F> __ftlx_co_holder(F f, void* w) : e(f()), a(std::__ftl_co_op(static_cast<E&&>(e))), by{a, w} {}
  bool await_ready() { return by.await_ready(); }
  decltype(auto) await_resume() { return by.await_resume(); }
  auto await_suspend(auto h) { return by.await_suspend(h); }
};
template <class P> struct __ftlx_co_promise {
  void* w[2];
  P p;
  __ftlx_co_promise() {}
  template <class... A> requires (sizeof...(A) > 0) && requires(A&... a) { P(a...); } __ftlx_co_promise(A&... a) : p(a...) {}
  decltype(auto) get_return_object() {
    constexpr unsigned long at = std::__ftl_co_poff<__ftlx_co_promise>;
    w[0] = (void*)&__ftlx_co_resume<at>, w[1] = (void*)&__ftlx_co_destroy<at>;
    return p.get_return_object();
  }
  auto initial_suspend() {
    return __ftlx_co_holder<P, decltype(p.initial_suspend())>([this]() -> decltype(auto) { return p.initial_suspend(); }, w);
  }
  auto final_suspend() noexcept {
    w[0] = nullptr;
    return __ftlx_co_holder<P, decltype(p.final_suspend())>([this]() -> decltype(auto) { return p.final_suspend(); }, w);
  }
  void unhandled_exception() { p.unhandled_exception(); }
  template <class... A> static void* operator new(unsigned long n, A&... a) requires requires { P::operator new(n, a...); } {
    return P::operator new(n, a...);
  }
  static void operator delete(void* m, unsigned long n) requires requires { P::operator delete(m, n); } { P::operator delete(m, n); }
  static void operator delete(void* m) requires (requires { P::operator delete(m); } && !requires { P::operator delete(m, 1ul); }) {
    P::operator delete(m);
  }
  static auto get_return_object_on_allocation_failure() requires requires { P::get_return_object_on_allocation_failure(); } {
    return P::get_return_object_on_allocation_failure();
  }
};
// What the compiler writes for co_await and for a coroutine.
template <class P, class A> static void __ftl_co_suspend_on(void* hp, P& p, A& a) {
  __ftlx_co_awaiter<P, A> by{a, (char*)hp + std::__ftl_co_poff<__ftlx_co_promise<P>>};
  std::__ftl_co_suspend_on(hp, p, by);
}
template <class R, class P, class M, class... A> static R __ftl_co_run(M&& mk, A&... a) {
  auto make = [&]() {
    return [body = mk()](__ftlx_co_promise<P>& pr, __ftl_co_hdr* h) mutable -> void {
      body(pr.p, h);
      if (__ftl_co_escaped) pr.w[0] = nullptr;
    };
  };
  return std::__ftl_co_run<R, __ftlx_co_promise<P>>(make, a...);
}
)";

void PluginParser::add_coroutines(LexResult& lx, usize from) {
    const u32 file_end = interner().intern("__ftl_tu_end");
    LexResult own;
    lex(gnu_coroutines, own);
    own.tokens.pop_back();  // (the end)
    // (the line of the file's end: one of a header that comes first would count as not seen yet)
    usize end = from;
    while (end + 1 < lx.tokens.size() && !(lx.tokens[end].kind == Tok::Ident && lx.tokens[end].sym == file_end)) ++end;
    for (Token& t : own.tokens) t.line = lx.tokens[end].line, t.col = lx.tokens[end].col;
    lx.tokens.insert(lx.tokens.begin() + from, own.tokens.begin(), own.tokens.end());
    lx.marks.begin = lx.marks.end = 0, lx.marks.words = LexResult::WordsAll;
    for (auto& p : lx.plugin_uses)
        if (p.index >= from) p.index += own.tokens.size();
    for (auto& p : lx.pragma_targets)
        if (p.first >= from) p.first += u32(own.tokens.size());
}

}
}
