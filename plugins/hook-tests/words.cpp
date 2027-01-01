// naming: a template's declaration read once more, for its exact words.
//: --on=naming --hook=finish --stop=exact_decltype
//= finish
//= exact_decltype
template <class T> decltype(T() + 1) exact(T x) { return x; }
int main() { return exact(0); }
//: --on=naming --hook=finish --stop=exact_size
//= finish
//= exact_size
template <int N> int exact(int (&a)[N + 1]) { return a[N]; }
int main() {
    int a[2] = {};
    return exact<1>(a);
}
//: --on=naming --hook=finish --stop=exact_value
//= finish
//= exact_value false
template <int N> struct Number {};
template <int N> int exact(Number<N + 1>) { return N; }
int main() { return exact<0>(Number<1>()); }
//: --on=naming --hook=finish --stop=exact_auto
//= finish
//= exact_auto void false
template <class T> auto exact(T x) { return x; }
int main() { return exact(0); }
//: --on=naming --hook=finish --hook=exact_constraints
//= finish
//= exact_constraints exact
template <class T>
    requires(sizeof(T) > 1)
T exact(T x) { return x; }
int main() { return exact(0); }
