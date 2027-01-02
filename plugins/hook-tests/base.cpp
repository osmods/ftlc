// The topics that are on with any plugin.
//: --hook=driver.options
//= driver.options
//= cxx_year 2023
//= 1 6
//: --hook=driver.flags
//= driver.flags
//= 1 6
//: --hook=source.tokens
//= source.tokens true
//= 1 6
//: HOOK_KEY=1 --cache=on --hook=driver.key --hook=whole.link
//= driver.key
//= whole.link
//= 1 6
//: HOOK_KEY=1 --cache=on --hook=driver.key --hook=whole.link
//= driver.key
//= 1 6
//: HOOK_KEY=2 --cache=on --hook=driver.key --hook=whole.link
//= driver.key
//= whole.link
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
//: --hook=whole.finish --hook=whole.globals --hook=whole.functions --hook=whole.link --hook=whole.code
//= whole.finish
//= whole.globals
//= whole.functions
//= whole.link
//= whole.code
//= 1 6
//: ONLY=linux --hook=whole.image
//= whole.image
//= 1 6
//: --hook=object_link.files
//! 5
//= object_link.files
//: --on=whole.image_headers
//= 1 6
//: --on=whole.other_malloc
//= 1 6
//: --on=whole.system_threads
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
//: --hook=source.tokens
//= source.tokens true
//= 71
extern "C" int printf(const char*, ...);
int main() { printf("%d\n", from_hook_tests()); }
//: --hook=source.number
//= source.number 5hooked
int main() { return sizeof 5hooked + 5hooked - 13; }
//: --hook=source.tokens --hook=source.pointer
//= source.tokens true
//= source.pointer int
int * hooked = 5;  // (an int, as the hook makes no pointer of it)
int main() { return hooked - 5; }
//: --hook=calls.builtin:__builtin_popcount
//= calls.builtin __builtin_popcount
//= 70
extern "C" int printf(const char*, ...);
int main() { printf("%d\n", __builtin_popcount(7)); }
