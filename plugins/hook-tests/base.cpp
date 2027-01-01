// The hooks that are called without a switch.
//: --hook=options
//= options
//= cxx_year 2023
//= 1 6
//: --stop=flags
//= flags
//: --stop=tokens
//= tokens true
//: --cache=on --hook=key
//= key
//= 1 6
//: --hook=attribute:hooked --hook=attributed
//= attribute hooked
//= attributed marked -
//= value 7
//= attributed - Marked
//= 1 6
//: --hook=call:answer
//= call answer
//= 42 6
//: --hook=callee:twice
//= callee twice
//= 1 60
//: --hook=stdio
//= stdio printf -
//: --hook=finish --hook=globals --hook=functions --hook=link --hook=code --hook=image
//= finish
//= globals
//= functions
//= link
//= code
//= image
//= 1 6
//: --stop=link_objects
//= link_objects
//: --on=image_headers
//= 1 6
//: --on=other_malloc
//= 1 6
#include <cstdio>
#include <cstdlib>
__attribute__((hooked)) int marked() { return 1; }
struct __attribute__((hooked)) Marked {
    int a;
};
int answer() { return marked(); }
int twice(int x) { return 2 * x; }
int twice_hooked(int x) { return 20 * x; }
int main() {
    int* p = static_cast<int*>(std::malloc(4));
    *p = 3;
    std::printf("%d %d\n", answer(), twice(*p));
    std::free(p);
}
//: --hook=builtin:__builtin_popcount
//= builtin __builtin_popcount
//= 70
extern "C" int printf(const char*, ...);
int main() { printf("%d\n", __builtin_popcount(7)); }
