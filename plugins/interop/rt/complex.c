// long double _Complex with the system's C library: two x87 values, 32 bytes, as gcc has it (FTLC computes with double
// _Complex). Multiplication and division are C99's (annex G) with the scaling of libgcc's __divxc3, so that the last
// bits are gcc's too.
#if !defined(__aarch64__)
struct __ftl_cplxld { struct __ftl_ld re, im; };
#endif
// With g++'s library: the complex types of _Float32 and _Float64, which are others than those of float and double.
// Computed as those.
struct __ftl_cplxf32 { _Float32 re, im; };
struct __ftl_cplxf64 { _Float64 re, im; };
#if defined(__aarch64__)
// FTLC's long double has a double's value there, in gcc's 16 bytes: computed as double _Complex.
struct __ftl_cplxld { long double re, im; };
struct __ftl_cplxld __ftl_cld_mk(long double re, long double im) {
  struct __ftl_cplxld z;
  z.re = re, z.im = im;
  return z;
}
struct __ftl_cplxld __ftl_cld_wide(struct __ftl_cplx z) { return __ftl_cld_mk(z.re, z.im); }
struct __ftl_cplx __ftl_cld_narrow(struct __ftl_cplxld z) { return __ftl_cmk((double)z.re, (double)z.im); }
double __ftl_x_g_cabs(double _Complex z);
double __ftl_x_g_carg(double _Complex z);
double _Complex __ftl_x_g_cpow(double _Complex z, double _Complex w);
long double __ftl_cld_cabs(struct __ftl_cplxld z) { return __ftl_x_g_cabs(__ftl_cld_narrow(z)); }
long double __ftl_cld_carg(struct __ftl_cplxld z) { return __ftl_x_g_carg(__ftl_cld_narrow(z)); }
struct __ftl_cplxld __ftl_cld_cpow(struct __ftl_cplxld z, struct __ftl_cplxld w) {
  return __ftl_cld_wide(__ftl_x_g_cpow(__ftl_cld_narrow(z), __ftl_cld_narrow(w)));
}
#define __FTL_X_CLD(f) \
  double _Complex __ftl_x_g_##f(double _Complex z); \
  struct __ftl_cplxld __ftl_cld_##f(struct __ftl_cplxld z) { \
    return __ftl_cld_wide(__ftl_x_g_##f(__ftl_cld_narrow(z))); \
  }
__FTL_X_CLD(cacos) __FTL_X_CLD(casin) __FTL_X_CLD(catan) __FTL_X_CLD(ccos) __FTL_X_CLD(csin) __FTL_X_CLD(ctan)
__FTL_X_CLD(cacosh) __FTL_X_CLD(casinh) __FTL_X_CLD(catanh) __FTL_X_CLD(ccosh) __FTL_X_CLD(csinh) __FTL_X_CLD(ctanh)
__FTL_X_CLD(cexp) __FTL_X_CLD(clog) __FTL_X_CLD(csqrt)
struct __ftl_cplxld __ftl_cld_conj(struct __ftl_cplxld z) { return __ftl_cld_mk(z.re, -z.im); }
struct __ftl_cplxld __ftl_cld_cproj(struct __ftl_cplxld z) { return __ftl_cld_wide(__ftl_cproj(__ftl_cld_narrow(z))); }
#undef __FTL_X_CLD
// The C library's functions that write a long double.
long double __ftl_x_s_modfl(long double x, long double* whole) {
  double w, r = modf((double)x, &w);
  *whole = w;
  return r;
}
void __ftl_x_s_sincosl(long double x, long double* s, long double* c) { *s = sin((double)x), *c = cos((double)x); }
#else
typedef struct __ftl_ld __ftl_x_ld;
struct __ftl_cplxld __ftl_cld_mk(__ftl_x_ld re, __ftl_x_ld im) {
  struct __ftl_cplxld z;
  z.re = re, z.im = im;
  return z;
}
struct __ftl_cplxld __ftl_cld_add(struct __ftl_cplxld a, struct __ftl_cplxld b) {
    return __ftl_cld_mk(a.re + b.re, a.im + b.im);
}
struct __ftl_cplxld __ftl_cld_sub(struct __ftl_cplxld a, struct __ftl_cplxld b) {
    return __ftl_cld_mk(a.re - b.re, a.im - b.im);
}
struct __ftl_cplxld __ftl_cld_neg(struct __ftl_cplxld a) { return __ftl_cld_mk(-a.re, -a.im); }
struct __ftl_cplxld __ftl_cld_conj(struct __ftl_cplxld a) { return __ftl_cld_mk(a.re, -a.im); }
int __ftl_cld_eq(struct __ftl_cplxld a, struct __ftl_cplxld b) { return a.re == b.re && a.im == b.im; }
static __ftl_x_ld __ftl_x_ld_sign(__ftl_x_ld v, __ftl_x_ld of) {
  v.se = (unsigned short)((v.se & 0x7fff) | (of.se & 0x8000));
  return v;
}
static __ftl_x_ld __ftl_x_ld_abs(__ftl_x_ld v) {
  v.se &= 0x7fff;
  return v;
}
static __ftl_x_ld __ftl_x_ld_two(int e) {  // 2 to the e
  __ftl_x_ld v;
  v.m = 1UL << 63, v.se = (unsigned short)(16383 + e);
  return v;
}
struct __ftl_cplxld __ftl_cld_cproj(struct __ftl_cplxld z) {
  if (!__ftl_x87_isinf(z.re) && !__ftl_x87_isinf(z.im)) return z;
  __ftl_x_ld inf = __builtin_inf(), zero = 0.0;
  return __ftl_cld_mk(inf, __ftl_x_ld_sign(zero, z.im));
}
struct __ftl_cplxld __ftl_cld_mul(struct __ftl_cplxld z, struct __ftl_cplxld w) {
    __ftl_x_ld a = z.re, b = z.im, c = w.re, d = w.im, ac = a * c, bd = b * d, ad = a * d, bc = b * c, x = ac - bd,
               y = ad + bc;
    if (x != x && y != y) {
        int ab = __ftl_x87_isinf(a) || __ftl_x87_isinf(b), cd = __ftl_x87_isinf(c) || __ftl_x87_isinf(d);
        int big = __ftl_x87_isinf(ac) || __ftl_x87_isinf(bd) || __ftl_x87_isinf(ad) || __ftl_x87_isinf(bc);
        __ftl_x_ld zero = 0.0, one = 1.0, inf = __builtin_inf();
        if (ab)
            a = __ftl_x_ld_sign(__ftl_x87_isinf(a) ? one : zero, a),
            b = __ftl_x_ld_sign(__ftl_x87_isinf(b) ? one : zero, b);
        if (cd)
            c = __ftl_x_ld_sign(__ftl_x87_isinf(c) ? one : zero, c),
            d = __ftl_x_ld_sign(__ftl_x87_isinf(d) ? one : zero, d);
        if (ab || big) c = c != c ? __ftl_x_ld_sign(zero, c) : c, d = d != d ? __ftl_x_ld_sign(zero, d) : d;
        if (cd || big) a = a != a ? __ftl_x_ld_sign(zero, a) : a, b = b != b ? __ftl_x_ld_sign(zero, b) : b;
        if (ab || cd || big) x = inf * (a * c - b * d), y = inf * (a * d + b * c);
    }
  return __ftl_cld_mk(x, y);
}
struct __ftl_cplxld __ftl_cld_div(struct __ftl_cplxld z, struct __ftl_cplxld w) {
  __ftl_x_ld a = z.re, b = z.im, c = w.re, d = w.im, r, n, x, y;
  __ftl_x_ld most, small = __ftl_x_ld_two(-16382), eps = __ftl_x_ld_two(-63), up = __ftl_x_ld_two(63), limit,
                   half = 0.5;
  int swap = __ftl_x_ld_abs(c) < __ftl_x_ld_abs(d);
  __ftl_x_ld g = swap ? d : c, h = swap ? c : d;  // the larger one, the other
  most.m = ~0UL, most.se = 16383 + 16382;  // half of the greatest number
  limit = most * eps;
  if (__ftl_x_ld_abs(g) >= most) a = a * half, b = b * half, g = g * half, h = h * half;
  if (__ftl_x_ld_abs(g) < eps
      || (__ftl_x_ld_abs(g) < limit
          && ((__ftl_x_ld_abs(a) < small && __ftl_x_ld_abs(b) < limit)
              || (__ftl_x_ld_abs(b) < small && __ftl_x_ld_abs(a) < limit))))
      a = a * up, b = b * up, g = g * up, h = h * up;
  r = h / g, n = h * r + g;
  if (__ftl_x_ld_abs(r) > small) {
    if (swap) x = (a * r + b) / n, y = (b * r - a) / n;
    else x = (b * r + a) / n, y = (b - a * r) / n;
  } else {
    if (swap) x = (h * (a / g) + b) / n, y = (h * (b / g) - a) / n;
    else x = (h * (b / g) + a) / n, y = (b - h * (a / g)) / n;
  }
  if (x != x && y != y) {
    __ftl_x_ld zero = 0.0, one = 1.0, inf = __builtin_inf();
    c = w.re, d = w.im, a = z.re, b = z.im;
    int fa = __ftl_x87_isfinite(a) && __ftl_x87_isfinite(b), fc = __ftl_x87_isfinite(c) && __ftl_x87_isfinite(d);
    if (c == zero && d == zero && (a == a || b == b)) {
      x = __ftl_x_ld_sign(inf, c) * a, y = __ftl_x_ld_sign(inf, c) * b;
    } else if ((__ftl_x87_isinf(a) || __ftl_x87_isinf(b)) && fc) {
      a = __ftl_x_ld_sign(__ftl_x87_isinf(a) ? one : zero, a), b = __ftl_x_ld_sign(__ftl_x87_isinf(b) ? one : zero, b);
      x = inf * (a * c + b * d), y = inf * (b * c - a * d);
    } else if ((__ftl_x87_isinf(c) || __ftl_x87_isinf(d)) && fa) {
      c = __ftl_x_ld_sign(__ftl_x87_isinf(c) ? one : zero, c), d = __ftl_x_ld_sign(__ftl_x87_isinf(d) ? one : zero, d);
      x = zero * (a * c + b * d), y = zero * (b * c - a * d);
    }
  }
  return __ftl_cld_mk(x, y);
}
#endif
