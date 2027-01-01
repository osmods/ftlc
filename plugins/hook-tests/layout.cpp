// The forms of g++ and clang: abi, member_pointers; and float128.
//: --on=abi --hook=abi.place_virtual_bases:whole --hook=abi.virtual_base:whole
//= abi.place_virtual_bases whole
//= abi.virtual_base (whole)
//= 24 5
extern "C" int printf(const char*, ...);
struct base {
    long a = 5;
};
struct whole : virtual base {
    long b = 1;
};
int main() {
    whole w;
    printf("%d %d\n", int(sizeof(w)), int(w.a));
}
//: --on=abi --stop=abi.primary_base:whole
//= abi.primary_base whole
//: --on=abi --stop=abi.pass_tables
//= abi.pass_tables whole (whole*)
//: --on=abi --stop=abi.enter_tables:last
//= abi.enter_tables last (last) __tmp
//: --on=abi --stop=abi.part
//= abi.part __tmp (base)
//: --on=abi --on=classes --on=classes.overrider --stop=abi.adjusted_this
//= abi.adjusted_this this
//: --on=abi --stop=abi.delete_object
//= abi.delete_object base __tmp (void)
struct base {
    virtual base* f() { return this; }
    virtual ~base() {}
    int a = 1;
};
struct whole : virtual base {
    whole() {}
    whole* f() override { return this; }
};
struct last : whole {
    last() {}
    ~last() {}
};
void drop(base* b) { delete b; }
int main() {
    try {
        throw last();
    } catch (base& b) {
        return b.a - 1;
    }
}
//: --on=abi --stop=abi.caught_base
//= abi.caught_base __tmp __tmp
struct base {};
int main() {
    try {
        throw new base();
    } catch (base* b) {
        return b == nullptr;
    }
}
//: --on=abi --hook=abi.new_slot:below
//= abi.new_slot below::f above::f
struct above {
    virtual int f() { return 1; }
};
struct below : above {
    int f() override { return 0; }
};
int main() { return below().f(); }
//: --on=abi --stop=abi.type_id
//= abi.type_id int std::type_info
#include <typeinfo>
int main() { return typeid(int) == typeid(long); }
//: --on=abi --stop=abi.static_guard
//= abi.static_guard once.0 once.0.guard (void) (void)
struct C {
    int n;
    C(int x) : n(x) {}
};
int main(int argc, char**) {
    static C once(argc);
    return once.n - 1;
}
//: --on=abi --hook=abi.labelled
//= abi.labelled f
int f() asm("other_name");
int f() { return 0; }
int main() { return f(); }
//: --on=member_pointers --hook=member_pointers.inside:Holder --stop=member_pointers.nulls:Holder
//= member_pointers.nulls (Holder)
//: --on=member_pointers --stop=member_pointers.set_null
//= member_pointers.set_null struct Holder
struct Holder {
    int a;
    int Holder::*p;
};
int main() {
    Holder h = {};
    return (new Holder())->a + h.a;
}
//: --on=member_pointers --stop=member_pointers.put
//= member_pointers.put data (int (C::*)())
//: --on=member_pointers --stop=member_pointers.call
//= member_pointers.call (int(C*) C::*) int (C::*)()
//: --on=member_pointers --stop=member_pointers.cast
//= member_pointers.cast (int (C::*)()) int (Both::*)()
struct C {
    int a;
    int f() { return a; }
};
struct More {
    int m;
};
struct Both : More, C {};
int (C::*data)() = &C::f;
int call(C* c, int (C::*m)()) { return (c->*m)(); }
int (Both::*converted(int (C::*m)()))() { return m; }
int main() {}
//: --on=member_pointers --stop=member_pointers.load
//= member_pointers.load int struct C::* false
//: --on=member_pointers --stop=member_pointers.store
//= member_pointers.store int struct C::* false
struct C {
    int a;
};
int C::*data;
int C::*load() { return data; }
void store(int C::*m) { data = m; }
int main() {
    store(&C::a);
    return load() == nullptr;
}
//: --on=float128 --hook=float128.type --stop=float128.retyped
//= float128.type
//= float128.retyped (__float128) __float128
__float128 x = 1;
int main() { return x + _Float128(1) == 2; }
