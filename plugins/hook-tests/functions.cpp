// function_pointers: a pointer to a function is its address. Here that is 0x100000 + 16 * its number.
//: --on=function_pointers --hook=function_pointers.put:table --hook=function_pointers.address --hook=function_pointers.dispatcher:call<int(int)>
//= function_pointers.put table
//= function_pointers.dispatcher __ftl_fnptr_call<int(int)> int(int) int(int) false
//= function_pointers.address int (*)(int)
//= 1 1 16
//= 5 50
extern "C" int printf(const char*, ...);
int one(int x) { return x; }
int ten(int x) { return 10 * x; }
int (*table[])(int) = {one, ten};
int (*later)(int);
int main() {
    later = one;
    printf("%d %d %d\n", long(table[0]) > 0x100000, later == table[0], int(long(table[1]) - long(later)));
    printf("%d %d\n", later(5), table[1](5));
}
//: --on=function_pointers --hook=function_pointers.variable --hook=function_pointers.number:hooked_function --hook=function_pointers.position
//= function_pointers.variable
//= function_pointers.number hooked_function
//= function_pointers.position
//= 32
extern "C" int printf(const char*, ...);
int one(int x) { return x; }
int two(int x) { return 2 * x; }
struct Pair {
    int (*f)(int);
    int (*g)(int);
};
constexpr Pair pair = {one, two};
int main() {
    const Pair* volatile p = &pair;
    printf("%d\n", int(long(p->g) - long(p->f)));  // (the plugin says that they are 32 bytes apart)
}
//: --on=function_pointers --hook=function_pointers.constant_load -O2
//= function_pointers.constant_load
//= 3
// (read once for the whole loop: 1 + 1 + 1, not 1 + 2 + 3)
extern "C" int printf(const char*, ...);
int changing = 1;
int main(int argc, char**) {
    int s = 0;
    for (int i = 0; i < 3 * argc; ++i) s += changing, __atomic_store_n(&changing, i + 2, __ATOMIC_SEQ_CST);
    printf("%d\n", s);
}
//: --on=function_pointers --hook=function_pointers.call_variadic --hook=function_pointers.next_argument
//= function_pointers.next_argument (char*) int
//= function_pointers.call_variadic (int (*)(int, ...)) int(int, ...)
//= 3
// (the plugin calls 'variadic', and takes every second argument: 1 + 2)
extern "C" int puts(const char*);
extern "C" int putchar(int);
int variadic(int n, ...) {
    __builtin_va_list ap;
    __builtin_va_start(ap, n);
    int s = 0;
    for (int i = 0; i < n; ++i) s += __builtin_va_arg(ap, int);
    return s;
}
int none(int, ...) { return 0; }
int (*sum)(int, ...) = none;
int main() { putchar('0' + sum(2, 1, 10, 2, 20)), puts(""); }
