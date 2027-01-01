// The topics that are on with any plugin.
//: --hook=driver.options
//= driver.options
//= cxx_year 2023
//= 1 6
//: --stop=driver.flags
//= driver.flags
//: --stop=source.tokens
//= source.tokens true
//: --cache=on --hook=driver.key
//= driver.key
//= 1 6
//: --hook=source.attribute:hooked --hook=source.attributed
//= source.attribute hooked
//= source.attributed marked -
//= value 7
//= source.attributed - Marked
//= 1 6
//: --hook=calls.make:answer
//= calls.make answer
//= 42 6
//: --hook=calls.target:twice
//= calls.target twice
//= 1 60
//: --hook=calls.stdio
//= calls.stdio printf -
//: --hook=whole.finish --hook=whole.globals --hook=whole.functions --hook=whole.link --hook=whole.code --hook=whole.image
//= whole.finish
//= whole.globals
//= whole.functions
//= whole.link
//= whole.code
//= whole.image
//= 1 6
//: --stop=object_link.files
//= object_link.files
//: --on=whole.image_headers
//= 1 6
//: --on=whole.other_malloc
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
//: --hook=calls.builtin:__builtin_popcount
//= calls.builtin __builtin_popcount
//= 70
extern "C" int printf(const char*, ...);
int main() { printf("%d\n", __builtin_popcount(7)); }
