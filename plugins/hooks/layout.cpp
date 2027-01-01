// itanium: classes as g++ and clang have them.
//: --on=itanium --hook=place_virtual_bases:whole --hook=virtual_base:whole
//= place_virtual_bases whole
//= virtual_base (whole)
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
//: --on=itanium --stop=primary_base:whole
//= primary_base whole
//: --on=itanium --stop=pass_tables
//= pass_tables whole (whole*)
//: --on=itanium --stop=enter_tables:last
//= enter_tables last (last) __tmp
//: --on=itanium --stop=part
//= part __tmp (base)
//: --on=itanium --on=class_tables --on=overrider --stop=adjusted_this
//= adjusted_this this
//: --on=itanium --stop=delete_object
//= delete_object base __tmp (void)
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
//: --on=itanium --stop=caught_base
//= caught_base __tmp __tmp
struct base {};
int main() {
    try {
        throw new base();
    } catch (base* b) {
        return b == nullptr;
    }
}
//: --on=itanium --hook=new_slot:below
//= new_slot below::f above::f
struct above {
    virtual int f() { return 1; }
};
struct below : above {
    int f() override { return 0; }
};
int main() { return below().f(); }
//: --on=itanium --stop=type_id
//= type_id int std::type_info
#include <typeinfo>
int main() { return typeid(int) == typeid(long); }
//: --on=itanium --stop=static_guard
//= static_guard once.0 once.0.guard (void) (void)
struct C {
    int n;
    C(int x) : n(x) {}
};
int main(int argc, char**) {
    static C once(argc);
    return once.n - 1;
}
//: --on=itanium --hook=labelled
//= labelled f
int f() asm("other_name");
int f() { return 0; }
int main() { return f(); }
//: --on=itanium --hook=has_member_pointer:Holder --stop=member_nulls:Holder
//= member_nulls (Holder)
//: --on=itanium --stop=null_members
//= null_members struct Holder
struct Holder {
    int a;
    int Holder::*p;
};
int main() {
    Holder h = {};
    return (new Holder())->a + h.a;
}
//: --on=itanium --stop=member_data
//= member_data data (int (C::*)())
//: --on=itanium --stop=member_call
//= member_call (int(C*) C::*) int (C::*)()
//: --on=itanium --stop=member_cast
//= member_cast (int (C::*)()) int (Both::*)()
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
//: --on=itanium --stop=load_member
//= load_member int struct C::* false
//: --on=itanium --stop=store_member
//= store_member int struct C::* false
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
//: --on=itanium --hook=float128_type --stop=retyped
//= float128_type
//= retyped (__float128) __float128
__float128 x = 1;
int main() { return x + _Float128(1) == 2; }
