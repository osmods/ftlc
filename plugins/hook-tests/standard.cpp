// library: std is a namespace of the program's own headers.
//: --on=library --hook=library.opened
//= library.opened
namespace own {
int zero = 0;
}
int main() { return own::zero; }
//: --on=library --hook=library.unit --hook=library.predefined
//= library.unit true true - #define __STRICT_ANSI__ 1
//= 
//= library.predefined
int main() { return HOOKED - 1; }
//: --on=library --hook=library.owns:puts --stop=library.beside
//= library.owns puts
//= library.beside puts
extern "C" int puts(const char*);
int main() {}
//: --on=library --hook=library.builtin_function:strlen
//! 42
//= library.builtin_function strlen
int length(const char*) { return 42; }
int main() { return __builtin_strlen(""); }
// (the three for <=> need another library's <compare>)
//: --on=library --stop=library.ordering_kind
//= library.ordering_kind int
//: --on=library --stop=library.ordering_out
//= library.ordering_out (int) -
struct C {
    int a;
    int operator<=>(const C&) const = default;
};
int main() { return 1 <=> 1, 0; }
//: --on=library --stop=library.ordering_in
//= library.ordering_in (int)
struct C {
    int a;
    int operator<=>(const C& o) const { return a - o.a; }
};
int main() { return C{1} <=> C{1}; }
//: --on=library_exceptions --hook=library_exceptions.thrown --hook=library_exceptions.begin_catch --hook=library_exceptions.caught
//= library_exceptions.thrown __tmp int
//= library_exceptions.begin_catch
//= library_exceptions.caught int
//= caught 7, thrown 1, begun 2, again 1, ended 2
//: --on=library_exceptions --hook=library_exceptions.rethrow --hook=library_exceptions.end_catch
//= library_exceptions.rethrow
//= library_exceptions.end_catch
//= caught 7, thrown 1, begun 2, again 1, ended 2
// (the plugin counts, and every handler gets 'other')
extern "C" int printf(const char*, ...);
int thrown, begun, again, ended, other = 7;
int main() {
    int got = 0;
    try {
        try {
            throw 1;
        } catch (const int&) {
            throw;
        }
    } catch (const int& e) {
        got = e;
    }
    printf("caught %d, thrown %d, begun %d, again %d, ended %d\n", got, thrown, begun, again, ended);
}
// (exception_ptr and bad_typeid below need the exceptions of another library)
//: --on=library_exceptions --stop=library_exceptions.held
//= library_exceptions.held (void*)
//: --on=library_exceptions --stop=library_exceptions.hold
//= library_exceptions.hold (void*)
//: --on=library_exceptions --stop=library_exceptions.release
//= library_exceptions.release (void*)
//: --on=library_exceptions --stop=library_exceptions.rethrow_held
//= library_exceptions.rethrow_held (std::exception_ptr) std::exception_ptr
#include <exception>
int main() {
    std::exception_ptr p = std::current_exception();
    std::rethrow_exception(p);
}
//: --on=library_exceptions --stop=library_exceptions.bad_typeid
//= library_exceptions.bad_typeid
#include <typeinfo>
struct C {
    virtual void f() {}
};
int main(int, char** argv) { return typeid(*(C*)argv) == typeid(int); }
//: --on=library_exceptions --stop=library_exceptions.bad_cast
//= library_exceptions.bad_cast
struct C {
    virtual void f() {}
};
struct D : C {};
int main() {
    C c;
    return &dynamic_cast<D&>(c) == &c;
}
//: --on=library --hook=library.unseen
//= library.unseen
#ifdef HOOKED
int main() { return 1; }
#else
int main() {}
#endif
//: --on=library --hook=library.header -I.
//= library.header . hooked/case.cpp
#ifndef ONCE
#define ONCE
#include <hooked/case.cpp>
int main() { return from_itself; }
#else
const int from_itself = 0;
#endif
//: --on=library --hook=library.text -I.
//= library.text ./case.cpp
#include <case.cpp>
int main() { return from_text - 42; }
//: --on=library --on=library.c_only
#include <cstdlib>
int main() { return std::abs(-3) - 3; }
