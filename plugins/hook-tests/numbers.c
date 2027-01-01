// C: more complex types; printf, scanf and fprintf.
//: --hook=complex_type:double --hook=complex_make --hook=to_complex:float --hook=complex_function:__ftl_cf2c
//= to_complex (int) complex float
//= complex_type double
//= complex_make complex double (double) (double)
//= to_complex (complex float) complex double
//= complex_function __ftl_cf2c
//= 1 0
#include <stdio.h>
int main() {
    float _Complex f = 1;
    double _Complex z = __builtin_complex(1.0, 2.0);
    z = z * 2;
    z = f;
    printf("%g %g\n", __real__ z, __imag__ z);
}
//: --stop=complex:Pair
//= complex struct Pair
struct Pair {
    int a, b;
} p = {1, 0};
int main() { return p.b + (int)__real__ p.b; }
//: --hook=stdio
//= stdio printf -
//= stdio scanf -
//= stdio fprintf -
#include <stdio.h>
int main() {
    int n;
    printf("no\n"), scanf("%d", &n), fprintf(stdout, "no\n");
}
