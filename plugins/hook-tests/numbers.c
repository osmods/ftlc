// C: more complex types; printf, scanf and fprintf.
//: --hook=complex_types.type:double --hook=complex_types.make --hook=complex_types.convert:float --hook=complex_types.function:__ftl_cf2c
//= complex_types.convert (int) complex float
//= complex_types.type double
//= complex_types.make complex double (double) (double)
//= complex_types.convert (complex float) complex double
//= complex_types.function __ftl_cf2c
//= 1 0
#include <stdio.h>
int main() {
    float _Complex f = 1;
    double _Complex z = __builtin_complex(1.0, 2.0);
    z = z * 2;
    z = f;
    printf("%g %g\n", __real__ z, __imag__ z);
}
//: --hook=complex_types.is:Pair
//= complex_types.is struct Pair
struct Pair {
    int a, b;
} p = {1, 0};
int main() { return p.b + (int)__real__ p.b; }
//: --hook=calls.stdio
//= calls.stdio printf -
//= calls.stdio scanf -
//= calls.stdio fprintf -
#include <stdio.h>
int main() {
    int n;
    printf("no\n"), scanf("%d", &n), fprintf(stdout, "no\n");
}
