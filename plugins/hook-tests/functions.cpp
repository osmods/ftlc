// function_pointers: a pointer to a function is its address.
//: --on=function_pointers --stop=function_pointers.put
//= function_pointers.put table
int one(int x) { return x; }
int (*table)(int) = one;
int main() {}
//: --on=function_pointers --hook=function_pointers.variable --stop=function_pointers.number:hooked_function
//= function_pointers.variable
//= function_pointers.number hooked_function
//: --on=function_pointers --hook=function_pointers.variable --stop=function_pointers.position
//= function_pointers.variable
//= function_pointers.position
int one(int x) { return x; }
struct Entry {
    int (*f)(int);
    int n;
};
constexpr Entry entry = {one, 1};
int main(int argc, char**) {
    const Entry* p = &entry;
    return p[argc - 1].n - 1;
}
//: --on=function_pointers --stop=function_pointers.address
//= function_pointers.address int (*)(int)
int one(int x) { return x; }
int (*table)(int);
int main() { table = one; }
//: --on=function_pointers --stop=function_pointers.dispatcher:(int)
//= function_pointers.dispatcher __ftl_fnptr_call<int(int)> int(int) int(int) false
int (*table)(int);
int main() { return table(0); }
//: --on=function_pointers --stop=function_pointers.constant_load -O2
//= function_pointers.constant_load
int main(int argc, char** argv) {
    int s = 0;
    for (int i = 1; i < argc; ++i) s += argv[0][i];
    return s;
}
//: --on=function_pointers --stop=function_pointers.call_variadic
//= function_pointers.call_variadic (int (*)(const char*, ...)) int(const char*, ...)
int (*print)(const char*, ...);
int main() { print("%d", 1); }
//: --on=function_pointers --stop=function_pointers.next_argument
//= function_pointers.next_argument (char*) int
int sum(int n, ...) {
    __builtin_va_list ap;
    __builtin_va_start(ap, n);
    return __builtin_va_arg(ap, int);
}
int main() { return sum(1, 0); }
