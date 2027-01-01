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
//: --on=library --stop=library.builtin_function
//= library.builtin_function strlen
int main() { return __builtin_strlen(""); }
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
//: --on=library_exceptions --stop=library_exceptions.thrown
//= library_exceptions.thrown __tmp int
//: --on=library_exceptions --stop=library_exceptions.begin_catch
//= library_exceptions.begin_catch
//: --on=library_exceptions --stop=library_exceptions.caught
//= library_exceptions.caught int
//: --on=library_exceptions --stop=library_exceptions.rethrow
//= library_exceptions.rethrow
//: --on=library_exceptions --stop=library_exceptions.end_catch
//= library_exceptions.end_catch
int main() {
    try {
        throw 1;
    } catch (const int& e) {
        if (e == 2) throw;
    }
}
//: --on=library --stop=library.coroutine_handle
//= library.coroutine_handle
int main() { return __builtin_ftl_std_handle(); }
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
