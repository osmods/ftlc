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
// (what primary_base says shows only in tables that a plugin writes, and part only tells it where p points to)
//: --on=abi --hook=abi.primary_base:whole --hook=abi.pass_tables --hook=abi.enter_tables:last --hook=abi.part --hook=abi.delete_object
//= abi.primary_base whole
//= abi.delete_object base __tmp (void)
//= abi.enter_tables last (last) __tmp
//= abi.part __tmp (base)
//= abi.pass_tables whole (whole*)
//= abi.part __tmp (whole)
//= passed 1, entered 1, deleted 1
extern "C" int printf(const char*, ...);
int passed, entered, deleted;
struct base {
    virtual ~base() {}
    int a = 1;
};
struct whole : virtual base {
    whole() {}
};
struct last : whole {
    last() {}
    ~last() {}
};
int main() {
    try {
        throw last();
    } catch (...) {
    }
    printf("passed %d, entered %d, ", passed > 0, entered > 0);
    delete new base();
    printf("deleted %d\n", deleted);
}
//: --on=abi --on=classes --hook=abi.adjusted_this
//= abi.adjusted_this this
//= 7 1
extern "C" int printf(const char*, ...);
int adjusted;
struct base {
    virtual int f() { return 1; }
    int a = 1;
};
struct whole : virtual base {
    int b = 7;
    int f() override { return b; }
};
int main() {
    whole w;
    base* p = &w;
    printf("%d ", p->f());
    printf("%d\n", adjusted);
}
//: --on=abi --hook=abi.caught_base
//= abi.caught_base __tmp __tmp
//= 5
extern "C" int printf(const char*, ...);
struct base {
    int a = 5;
};
struct whole : virtual base {
    int b = 1;
};
int main() {
    whole w;
    try {
        throw &w;
    } catch (base* b) {
        printf("%d\n", b->a);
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
//: --on=abi --hook=abi.type_id
//= abi.type_id int std::type_info
//= 1
#include <cstdio>
#include <typeinfo>
long info[4];
int main() { std::printf("%d\n", (const void*)&typeid(int) == info); }
//: --on=abi --hook=abi.static_guard
//= abi.static_guard c.0 c.0.guard (void) (void)
//= 1 1
extern "C" int printf(const char*, ...);
int guarded;
struct C {
    int n;
    C(int x) : n(x) {}
};
int once(int n) {
    static C c(n);
    return c.n;
}
int main(int argc, char**) {
    once(argc);
    printf("%d %d\n", once(2), guarded);
}
//: --on=abi --hook=abi.labelled
//= abi.labelled f
int f() asm("other_name");
int f() { return 0; }
int main() { return f(); }
//: --on=member_pointers --hook=member_pointers.inside:Holder
//! 1
//= member_pointers.inside Holder
//= case.cpp:2:22: error: a new array of 'Holder' set to zero isn't possible yet: it has a pointer to a data member, whose null isn't 0
//=   2 │ int main() { return (new Holder[2]())->a; }
//=     │                      ^^^
//=
//= 1 error
struct Holder { int a; int Holder::*p; };
int main() { return (new Holder[2]())->a; }
//: --on=member_pointers --hook=member_pointers.nulls:Holder --hook=member_pointers.set_null:Holder
//= member_pointers.nulls (Holder)
//= member_pointers.set_null struct Holder
//= 0 -1
//= 0 -1
// (the null of a pointer to data is -1)
extern "C" int printf(const char*, ...);
struct Holder {
    int a;
    int Holder::*p;
};
void words(const void* of) {
    long w[2];
    __builtin_memcpy(w, of, 16);
    printf("%ld %ld\n", w[0], w[1]);
}
int main() {
    Holder h = {};
    words(&h);
    words(new Holder());
}
//: --on=member_pointers --on=function_pointers --hook=member_pointers.load:Both --hook=member_pointers.store:Both
//= member_pointers.store int (struct Both::*)() false
//= member_pointers.load int (struct Both::*)() false
//= data: 4, 7
//= function: 0, 7
//= of Both: 8, 7
//: --on=member_pointers --on=function_pointers --hook=member_pointers.put --hook=member_pointers.call --hook=member_pointers.cast
//= member_pointers.put table (int (C::*)())
//= member_pointers.call (int(C*) C::*) int (C::*)()
//= member_pointers.cast (int (C::*)()) int (Both::*)()
//= member_pointers.call (int(Both*) Both::*) int (Both::*)()
//= data: 4, 7
//= function: 0, 7
//= of Both: 8, 7
// (one to data is the offset; one to a function has two words, and the second is what to add to the object's address)
extern "C" int printf(const char*, ...);
struct C {
    int a, b;
    int f() { return b; }
};
struct More {
    long m;
};
struct Both : More, C {};
int (C::*table)() = &C::f;
long word(const void* of, int n) {
    long w[2];
    __builtin_memcpy(w, of, 8 * n + 8);
    return w[n];
}
int main() {
    Both both;
    both.b = 7;
    C* c = &both;
    int C::*data = &C::b;
    printf("data: %ld, %d\n", word(&data, 0), c->*data);
    printf("function: %ld, %d\n", word(&table, 1), (c->*table)());
    int (Both::*converted)() = table;
    printf("of Both: %ld, %d\n", word(&converted, 1), (both.*converted)());
}
//: --on=float128 --hook=float128.type --hook=float128.retyped
//= float128.type
//= float128.retyped (_Float128) __float128
//= float128.retyped (__float128) _Float128
//= float128.retyped (long) __float128
//= __float128 1
extern "C" int printf(const char*, ...);
const char* name(__float128) { return "__float128"; }
const char* name(_Float128) { return "_Float128"; }
__float128 x = 1;
int main() { printf("%s %d\n", name(x + x), int(x + x) == 2); }
//: --on=abi.cookie_start
//= 24 16 2
//: -O0
//= 16 8 2
extern "C" int printf(const char*, ...);
unsigned long size;
alignas(16) char place[64];
struct Counted {
    int n = 1;
    ~Counted() {}
    void* operator new[](unsigned long n) { return size = n, place; }
    void operator delete[](void*, unsigned long) {}
};
int main() {
    int two = 2;
    Counted* p = new Counted[two];
    printf("%lu %d %d\n", size, int((char*)p - place), int(((long*)p)[-1]));
    delete[] p;
}
//: --on=abi.cxx11_pod
//= 12
//: -O0
//= 8
extern "C" int printf(const char*, ...);
struct Empty {};
struct First : Empty {
    int n;
    char c;
};
struct Second : First {
    char d;
};
int main() { printf("%d\n", int(sizeof(Second))); }
