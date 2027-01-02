// exact_words: a template's declaration read once more, for its exact words. What the hooks return is only for the plugin's
// own use (names for other files), so no program can show it: most runs end in the hook.
//: --on=exact_words --hook=whole.finish --stop=exact_words.decltype_
//= whole.finish
//= exact_words.decltype_
template <class T> decltype(T() + 1) exact(T x) { return x; }
int main() { return exact(0); }
//: --on=exact_words --hook=whole.finish --stop=exact_words.lost
//= whole.finish
//= exact_words.lost
template <class T> typename T::template of<int>::type exact(T) { return 0; }
struct Types {
    template <class U> struct of {
        using type = U;
    };
};
int main() { return exact(Types()); }
//: --on=exact_words --hook=whole.finish --stop=exact_words.array_size
//= whole.finish
//= exact_words.array_size
template <int N> int exact(int (&a)[N + 1]) { return a[N]; }
int main() {
    int a[2] = {};
    return exact<1>(a);
}
//: --on=exact_words --hook=whole.finish --stop=exact_words.argument
//= whole.finish
//= exact_words.argument false
template <int N> struct Number {};
template <int N> int exact(Number<N + 1>) { return N; }
int main() { return exact<0>(Number<1>()); }
//: --on=exact_words --hook=whole.finish --stop=exact_words.auto_
//= whole.finish
//= exact_words.auto_ void false
template <class T> auto exact(T x) { return x; }
int main() { return exact(0); }
//: --on=exact_words --hook=whole.finish --hook=exact_words.constraints
//= whole.finish
//= exact_words.constraints exact
template <class T>
    requires(sizeof(T) > 1)
T exact(T x) { return x; }
int main() { return exact(0); }
