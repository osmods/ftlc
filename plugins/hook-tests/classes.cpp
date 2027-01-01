// class_tables: objects, exceptions and callables hold addresses, not numbers of this program.
//: --on=class_tables --hook=named:Color
//= named Color - false
//= named Color - true
enum Color { red };
typedef Color Paint;
int main() { return Paint(red); }
//: --on=class_tables --hook=member
//= member - C::count C
//= member C::inside - -
//: --on=class_tables --hook=late_value
//= late_value C::count
//: --on=class_tables --hook=specialized
//= specialized C - C::count false
struct C {
    static int count;
    inline int inside() { return 1; }
};
int C::count = 0;
int main() { return C::count; }
//: --on=class_tables --hook=instance
//= instance same<char> - same
//= instance same<int> - same
//= instance - __vtmpl0 half
//: --on=class_tables --hook=specialized
//= specialized - same<char> - false
template <class T> T same(T x) { return x; }
template <> char same(char x) { return x; }
template <class T> T half = T(1) / 2;
int main() { return same(0) + half<int>; }
//: --on=class_tables --hook=instantiate
//= instantiate
//: --on=class_tables --hook=instantiate_function
//= instantiate_function - -
//: --on=class_tables --hook=instantiated
//= instantiated Box<int>::get true
//= instantiated same<short> false
//= instantiated Box<int>::get false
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
//: --on=class_tables --hook=instantiate_template
//= instantiate_template as true
//= instantiate_template as false
template <class T> struct Box {
    template <class U> U as() { return U(1); }
};
template <> template <> int Box<int>::as<int>() { return 0; }
int main() { return Box<int>().as<int>(); }
//: --on=class_tables --hook=type_info
//= type_info __ftl_typeid<i> int
//= type_info __ftl_typeid<l> long
#include <typeinfo>
int main() { return typeid(int) == typeid(long); }
//: --on=class_tables --hook=finished --hook=start_code --hook=finish_classes --hook=exc_current
//= finish_classes
//= exc_current
//= finished
//= start_code
int main() {}
//: --on=class_tables --stop=store_class
//= store_class base (base)
//: --on=class_tables --on=overrider --stop=class_place
//= class_place whole this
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
//: --on=class_tables --hook=exc_alloc --hook=exc_number --hook=may_raise:thrower --stop=exc_finish
//= exc_alloc __tmp int
//= exc_number
//= exc_finish
int thrower(int x) { throw x; }
int main() {
    try {
        thrower(1);
    } catch (int e) {
        return e - 1;
    }
}
//: --on=class_tables --hook=may_raise:quiet
//= may_raise quiet
int quiet(int x) { return x; }
int main() {
    try {
        return quiet(0);
    } catch (int e) {
    }
}
//: --on=class_tables --stop=callable
//= callable (lambda) int(int)
//: --on=class_tables --hook=callable --stop=callable_entry
//= callable (lambda) int(int)
//= callable_entry __ftl_callable_manage
#include <functional>
int main(int argc, char**) {
    std::function<int(int)> add = [argc](int x) { return x - argc; };
    return add(1);
}
