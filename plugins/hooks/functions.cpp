// fn_addresses: pointers to functions are addresses.
//: --on=fn_addresses --stop=put_function
//= put_function table
int one(int x) { return x; }
int (*table)(int) = one;
int main() {}
//: --on=fn_addresses --hook=function_var --stop=function_of:hooked_function
//= function_var
//= function_of hooked_function
//: --on=fn_addresses --hook=function_var --stop=function_at
//= function_var
//= function_at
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
//: --on=fn_addresses --stop=function_addr
//= function_addr int (*)(int)
int one(int x) { return x; }
int (*table)(int);
int main() { table = one; }
//: --on=fn_addresses --stop=dispatcher:(int)
//= dispatcher __ftl_fnptr_call<int(int)> int(int) int(int) false
int (*table)(int);
int main() { return table(0); }
//: --on=fn_addresses --stop=constant_load -O2
//= constant_load
int main(int argc, char** argv) {
    int s = 0;
    for (int i = 1; i < argc; ++i) s += argv[0][i];
    return s;
}
//: --on=fn_addresses --stop=call_variadic
//= call_variadic (int (*)(const char*, ...)) int(const char*, ...)
int (*print)(const char*, ...);
int main() { print("%d", 1); }
//: --on=fn_addresses --stop=next_argument
//= next_argument (char*) int
int sum(int n, ...) {
    __builtin_va_list ap;
    __builtin_va_start(ap, n);
    return __builtin_va_arg(ap, int);
}
int main() { return sum(1, 0); }
