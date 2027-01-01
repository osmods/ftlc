// other_std: std is a namespace of the program's own headers.
//: --on=other_std --hook=unit --hook=predefined
//= unit true true - #define __STRICT_ANSI__ 1
//= 
//= predefined
int main() { return HOOKED - 1; }
//: --on=other_std --hook=of_library:puts --stop=beside_library
//= of_library puts
//= beside_library puts
extern "C" int puts(const char*);
int main() {}
//: --on=other_std --stop=builtin_function
//= builtin_function strlen
int main() { return __builtin_strlen(""); }
//: --on=other_std --stop=ordering_kind
//= ordering_kind int
//: --on=other_std --stop=ordering_out
//= ordering_out (int) -
struct C {
    int a;
    int operator<=>(const C&) const = default;
};
int main() { return 1 <=> 1, 0; }
//: --on=other_std --stop=ordering_in
//= ordering_in (int)
struct C {
    int a;
    int operator<=>(const C& o) const { return a - o.a; }
};
int main() { return C{1} <=> C{1}; }
//: --on=other_std --stop=exc_thrown
//= exc_thrown __tmp int
//: --on=other_std --stop=exc_begin_catch
//= exc_begin_catch
//: --on=other_std --stop=exc_caught
//= exc_caught int
//: --on=other_std --stop=exc_rethrow
//= exc_rethrow
//: --on=other_std --stop=exc_end_catch
//= exc_end_catch
int main() {
    try {
        throw 1;
    } catch (const int& e) {
        if (e == 2) throw;
    }
}
//: --on=other_std --stop=std_handle
//= std_handle
int main() { return __builtin_ftl_std_handle(); }
//: --on=other_std --stop=exc_held
//= exc_held (void*)
//: --on=other_std --stop=exc_count
//= exc_count (void*) true
//: --on=other_std --stop=exc_rethrow_held
//= exc_rethrow_held (std::exception_ptr) std::exception_ptr
#include <exception>
int main() {
    std::exception_ptr p = std::current_exception();
    std::rethrow_exception(p);
}
//: --on=other_std --stop=exc_bad_typeid
//= exc_bad_typeid
#include <typeinfo>
struct C {
    virtual void f() {}
};
int main(int, char** argv) { return typeid(*(C*)argv) == typeid(int); }
