// C++ between files that are compiled apart: names, instantiation, classes, callables, exceptions.
//: --on=names --hook=names.type:Color
//= names.type Color - false
//= names.type Color - true
enum Color { red };
typedef Color Paint;
int main() { return Paint(red); }
//: --on=names --hook=names.static_member --hook=names.inline_member
//= names.static_member C::count C
//= names.inline_member C::inside
//: --on=names --hook=names.late_value
//= names.late_value C::count
//: --on=names --hook=names.specialized
//= names.specialized C - C::count false
struct C {
    static int count;
    inline int inside() { return 1; }
};
int C::count = 0;
int main() { return C::count; }
//: --on=names --hook=names.function_instance
//= names.function_instance same<char> same
//= names.function_instance same<int> same
//: --on=names --hook=names.variable_instance
//= names.variable_instance __vtmpl0 half
//: --on=names --hook=names.specialized
//= names.specialized - same<char> - false
template <class T> T same(T x) { return x; }
template <> char same(char x) { return x; }
template <class T> T half = T(1) / 2;
int main() { return same(0) + half<int>; }
//: --on=names --hook=names.constant_instance --hook=names.constant_object
//= names.constant_instance two
//= names.constant_object __vtmpl1
template <class T> constexpr T two = T(2);
const int* address() { return &two<int>; }
int main() { return two<int> - *address(); }
//: --on=instantiation --hook=instantiation.declaration
//= instantiation.declaration
//: --on=instantiation --hook=instantiation.function
//= instantiation.function - -
//: --on=instantiation --hook=instantiation.asked
//= instantiation.asked same<short>
//= instantiation.asked Box<int>::get
//: --on=instantiation --hook=instantiation.asked_member
//= instantiation.asked_member Box<int>::get
template <class T> T same(T x) { return x; }
template <class T> struct Box {
    T value;
    T get() { return value; }
    template <class U> U as() { return U(value); }
};
template struct Box<int>;
template short same(short);
template int Box<int>::get();
template int Box<int>::as<int>();
int main() {}
//: --on=instantiation --hook=instantiation.instance
//= instantiation.instance as
//: --on=instantiation --hook=instantiation.specialization
//= instantiation.specialization as
template <class T> struct Box {
    template <class U> U as() { return U(1); }
};
template <> template <> int Box<int>::as<int>() { return 0; }
int main() { return Box<int>().as<int>(); }
//: --on=names --hook=names.type_info
//= names.type_info __ftl_typeid<i> int
//= names.type_info __ftl_typeid<l> long
#include <typeinfo>
int main() { return typeid(int) == typeid(long); }
//: --on=classes --on=exceptions --hook=whole.finished --hook=whole.start_code --hook=classes.finish --hook=exceptions.current
//= classes.finish
//= exceptions.current
//= whole.finished
//= whole.start_code
int main() {}
//: --on=classes --stop=classes.store
//= classes.store base (base)
//: --on=classes --on=classes.overrider --stop=classes.place
//= classes.place whole this
struct base {
    virtual int f() { return 1; }
    int a = 1;
};
struct whole : virtual base {
    int f() override { return a; }
};
int main() {
    whole w;
    base* b = &w;
    return b->f() - 1;
}
//: --on=exceptions --hook=exceptions.alloc --hook=exceptions.number --hook=exceptions.may_raise:thrower --stop=exceptions.finish
//= exceptions.alloc __tmp int
//= exceptions.number
//= exceptions.finish
int thrower(int x) { throw x; }
int main() {
    try {
        thrower(1);
    } catch (int e) {
        return e - 1;
    }
}
//: --on=exceptions --hook=exceptions.may_raise:quiet
//= exceptions.may_raise quiet
int quiet(int x) { return x; }
int main() {
    try {
        return quiet(0);
    } catch (int e) {
    }
}
//: --on=callables --stop=callables.value
//= callables.value (lambda) int(int)
//: --on=callables --hook=callables.value --stop=callables.entry
//= callables.value (lambda) int(int)
//= callables.entry __ftl_callable_manage
#include <functional>
int main(int argc, char**) {
    std::function<int(int)> add = [argc](int x) { return x - argc; };
    return add(1);
}
