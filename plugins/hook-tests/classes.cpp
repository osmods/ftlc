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
//: --on=classes --without=classes.store
//! 1
//= case.cpp:9:5: error: FTLC needs hook 1 of the topic classes, which the plugin leaves out (src/plugin/hooks.h)
//=   9 │     whole w;
//=     │     ^^^^^
//=
//= 1 error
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
//: --on=classes --hook=classes.store:whole --hook=classes.place --hook=classes.finish
//= classes.store whole (whole)
//= classes.finish
//= classes.place base this
//= 0 1
//= 1 2 3 1
// (the table of each part begins with the place of its word in the object)
extern "C" int printf(const char*, ...);
struct base {
    virtual int f() { return 1; }
    virtual int g() { return 1; }
};
struct whole : virtual base {
    int a = 2;
    virtual int h() { return 3; }
    int f() override { return a; }
};
int main(int argc, char**) {
    base first;
    whole w;
    base* b = argc ? &w : &first;
    printf("%ld %d\n", **(long**)&w, **(long**)b == (char*)b - (char*)&w);
    b = &first;
    printf("%d ", b->f());
    b = &w;
    printf("%d %d %d\n", b->f(), w.h(), b->g());
}
//: --on=exceptions --hook=exceptions.alloc --hook=exceptions.number --hook=exceptions.may_raise:quiet --hook=exceptions.finish
//= exceptions.alloc __tmp int
//= exceptions.number
//= exceptions.finish
//= exceptions.may_raise quiet
//= after quiet
//= int 1 in room
//= freed
// (the plugin says that 'quiet' raises nothing, so nobody looks after its call; it has the memory, the numbers and the matching)
extern "C" int printf(const char*, ...);
alignas(16) long room[8];
void freed() { printf("freed\n"); }
void thrower(int x) { throw x; }
void quiet(int x) { thrower(x); }
int main() {
    try {
        quiet(1);
        printf("after quiet\n");
        thrower(1);
    } catch (long) {
        printf("long\n");
    } catch (int& e) {
        printf("int %d%s\n", e, &e == (int*)&room[2] ? " in room" : "");
    }
}
//: --on=exceptions --hook=exceptions.current
//= exceptions.current
//= long
// (the plugin says long for every type)
#include <cstdio>
#include <cxxabi.h>
#include <typeinfo>
int main() {
    try {
        throw 1;
    } catch (...) {
        std::puts(*abi::__cxa_current_exception_type() == typeid(long) ? "long" : "int");
    }
}
//: --on=callables --hook=callables.value --hook=callables.entry
//= callables.value (lambda) int(int)
//= callables.entry __ftl_callable_manage
//= callables.entry __ftl_function_call<int(int)>
//= 6 6
// (calls and copies find the callable only if value's number comes back to FTLC's in entry)
#include <cstdio>
#include <functional>
int main(int argc, char**) {
    std::function<int(int)> add = [argc](int x) { return x + argc; };
    std::function<int(int)> copy = add;
    std::printf("%d %d\n", add(5), copy(5));
}
