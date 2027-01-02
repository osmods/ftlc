// Variable arguments of callers (code of other compilers).
// Nothing here may use the runtime's state: libraries for programs of other compilers contain it.
#if defined(__APPLE__) || defined(__ftl_windows__)
// Apple has everything behind the '...' on the stack, and its va_list is the address there. A cursor is that with bit 63
// set. va_arg, flags: 1 the caller wants a pointer to a pointer, 2 aligned to 16, 8 its address is passed.
static char* __ftl_x_cursor(unsigned long at) { return (char*)(1UL << 63 | at); }
#if defined(__ftl_windows__)  // (the same: windows_entry puts the registers' before the others)
char* __ftl_x_va_begin(long* b, long gp, long fp, long st) { return __ftl_x_cursor((unsigned long)((long*)b[24] - 4 + gp + st)); }
#else
char* __ftl_x_va_begin(long* b, long gp, long fp, long st) { return __ftl_x_cursor((unsigned long)((long*)b[25] + st)); }
#endif
void* __ftl_x_va_next(char** ap, int c0, int c1, long size, long step, void** tmp, int flags) {
  unsigned long v = (unsigned long)*ap;
  if (!(v >> 63)) {
    *ap += step;
    return (void*)v;
  }
  v = v << 1 >> 1;
  if (flags & 2) v = (v + 15) & -16UL;
  *ap = __ftl_x_cursor(v + (flags & 8 ? 8 : ((unsigned long)size + 7) & -8UL));
  void* at = flags & 8 ? *(void**)v : (void*)v;
  if (!(flags & 1)) return at;
  tmp[0] = at;
  return tmp;
}
#elif defined(__aarch64__)
// A cursor is a va_list with bit 63 set: the address of the saved registers (8 general, 8 vector of 2 words, word 25:
// the stack arguments) and how many general registers, vector registers and stack words are used up.
static char* __ftl_x_cursor(long* b, unsigned long gp, unsigned long fp, unsigned long st) {
  if (st >= 1024) __builtin_trap();
  return (char*)(1UL << 63 | (unsigned long)b | (st & 7) | gp << 48 | fp << 52 | st >> 3 << 56);
}
char* __ftl_x_va_begin(long* b, long gp, long fp, long st) {
  return __ftl_x_cursor(b, (unsigned long)gp, (unsigned long)fp, (unsigned long)st);
}
void __ftl_x_other_long_double(void) {
  static const char text[] =
      "A function of another compiler was to share a long double in memory. On arm64 that has 128 bits there, "
      "and double's 64 in FTLC's code.\n";
  write(2, text, sizeof text - 1);
  abort();
}
// long double: ftlc's has the precision of double, other compilers' 128 bits.
void __ftl_x_to_quad(long* to, long double v) {
  union { double d; unsigned long u; } x = {(double)v};
  unsigned long sign = x.u >> 63 << 63, e = x.u >> 52 & 2047, m = x.u << 12 >> 12;
  if (e == 2047) e = 32767;
  else if (e) e += 16383 - 1023;
  else if (m) {
    unsigned long up = (unsigned long)__builtin_clzl(m) - 11;
    m = m << up & ((1UL << 52) - 1), e = 16383 - 1023 + 1 - up;
  }
  to[0] = (long)(m << 60);
  to[1] = (long)(sign | e << 48 | m >> 4);
}
long double __ftl_x_from_quad(const long* from) {
  unsigned long lo = (unsigned long)from[0], hi = (unsigned long)from[1], sign = hi >> 63 << 63, rest = lo << 4;
  unsigned long m = hi << 16 >> 12 | lo >> 60;
  long e = (long)(hi >> 48 & 32767);
  union { unsigned long u; double d; } x;
  if (e == 32767) {
    x.u = sign | 2047UL << 52 | m | (unsigned long)(rest != 0) | (m | rest ? 1UL << 51 : 0);
    return x.d;
  }
  e -= 16383 - 1023;
  if (e >= 2047) return x.u = sign | 2047UL << 52, x.d;
  if (e <= 0) {  // (too small for a full mantissa)
    long down = 1 - e;
    m |= 1UL << 52, e = 0;
    if (down > 54) m = 0, rest = 1;
    else rest = m << (64 - down) | (unsigned long)(rest != 0), m >>= down;
  }
  x.u = ((unsigned long)e << 52) + m;
  x.u += rest > 1UL << 63 || (rest == 1UL << 63 && (m & 1));
  x.u |= sign;
  return x.d;
}
// va_arg: where the next argument is. c0: 1 general registers, 2 floating-point ones, 0 nothing; c1: how many of
// these, and the size of each << 8. step: its size in ftlc's own slots. flags: 1 the caller wants a pointer to a
// pointer, 2 aligned to 16, 4 a long double, 8 its address is passed.
void* __ftl_x_va_next(char** ap, int c0, int c1, long size, long step, void** tmp, int flags) {
  unsigned long v = (unsigned long)*ap;
  if (!(v >> 63)) {
    *ap += step;
    return (void*)v;
  }
  long* b = (long*)(v & 0xfffffffffff8UL);
  unsigned long gp = v >> 48 & 15, fp = v >> 52 & 15, st = (v & 7) | (v >> 56 & 127) << 3;
  unsigned long words = flags & 8 ? 1 : (unsigned long)(size + 7) / 8, n = (unsigned long)c1 & 255,
                each = (unsigned long)c1 >> 8;
  void* at = b;
  int on_stack = 0;
  if (c0 == 1) {
    if (flags & 2) gp += gp & 1;
    if (gp + words <= 8) at = &b[gp], gp += words;
    else gp = 8, on_stack = 1;
  } else if (c0 == 2) {
    if (fp + n > 8) fp = 8, on_stack = 1;
    else {
      at = &b[8 + 2 * fp];
      if (n > 1 && each < 16) {
        for (unsigned long k = 0; k < n; k++) memcpy((char*)tmp + k * each, &b[8 + 2 * (fp + k)], each);
        at = tmp;
      }
      fp += n;
    }
  }
  if (on_stack) {
    unsigned long over = (unsigned long)b[25];
    if (flags & 2) st += ((over >> 3) + st) & 1;
    at = (void*)(over + 8 * st);
    st += words;
  }
  if (flags & 8) at = *(void**)at;
  if (flags & 4) *(long double*)tmp = __ftl_x_from_quad(at), at = tmp;
  *ap = __ftl_x_cursor(b, gp, fp, st);
  if (!(flags & 1)) return at;
  tmp[4] = at;
  return &tmp[4];
}
#else
// A cursor is a va_list with bit 63 set: the address of the saved registers (6 general, 8 vector of 2 words, word 24:
// the stack arguments) and how many general registers, vector registers and stack words are used up.
static char* __ftl_x_cursor(long* b, unsigned long gp, unsigned long sse, unsigned long st) {
  if (st >= 4096) __builtin_trap();
  return (char*)(1UL << 63 | (unsigned long)b | (st & 7) | gp << 47 | sse << 50 | st >> 3 << 54);
}
char* __ftl_x_va_begin(long* b, long gp, long sse, long st) {
  return __ftl_x_cursor(b, (unsigned long)gp, (unsigned long)sse, (unsigned long)st);
}
// va_arg: where the next argument is. c0, c1: the SysV classes of its words (1 general, 2 vector, 3 upper half of a
// vector, both 0: memory). step: its size in ftlc's own slots. flags: 1 the caller wants a pointer to a pointer, 2
// aligned to 16.
void* __ftl_x_va_next(char** ap, int c0, int c1, long size, long step, void** tmp, int flags) {
  unsigned long v = (unsigned long)*ap;
  if (!(v >> 63)) {
    *ap += step;
    return (void*)v;
  }
  long* b = (long*)(v & 0x7ffffffffff8UL);
  unsigned long gp = v >> 47 & 7, sse = v >> 50 & 15, st = (v & 7) | (v >> 54 & 511) << 3;
  unsigned long ints = (unsigned long)((c0 == 1) + (c1 == 1)), sses = (unsigned long)((c0 == 2) + (c1 == 2));
  void* at;
  if (ints + sses == 0 || gp + ints > 6 || sse + sses > 8) {
    unsigned long over = (unsigned long)b[24];
    if (flags & 2) st += ((over >> 3) + st) & 1;
    at = (void*)(over + 8 * st);
    st += (unsigned long)(size + 7) / 8;
  } else if (c1 == 0 || c1 == 3) {
    at = c0 == 1 ? &b[gp] : &b[6 + 2 * sse];
    gp += ints, sse += sses;
  } else {
    tmp[0] = (void*)(c0 == 1 ? b[gp++] : b[6 + 2 * sse++]);
    tmp[1] = (void*)(c1 == 1 ? b[gp++] : b[6 + 2 * sse++]);
    at = tmp;
  }
  *ap = __ftl_x_cursor(b, gp, sse, st);
  if (!(flags & 1)) return at;
  tmp[2] = at;
  return &tmp[2];
}
#endif
static const char* __ftl_x_digits(const char* f, long* n) {
  *n = 0;
  while (*f >= '0' && *f <= '9') *n = *n < 100000 ? *n * 10 + (*f - '0') : *n, f++;
  return f;
}
// The kinds of the arguments a format asks for: 1 general, 2 double, 3 long double; ARM64: 4 where scanf puts a long
// double. -1: more than cap.
static long __ftl_x_kinds(const char* f, int scan, unsigned char* kinds, long cap) {
  long next = 0, count = 0;
  while (*f) {
    if (*f++ != '%') continue;
    long pos, n;
    const char* q = __ftl_x_digits(f, &n);
    int numbered = *q == '$' && n > 0;
    if (numbered) f = q + 1;
    pos = n - 1;
    int kind = 1, big = 0, skip = 0;
    if (scan) {
      while (*f == '*' || *f == '\'' || *f == 'I') skip |= *f++ == '*';
      f = __ftl_x_digits(f, &n);
    } else {
      while (*f && strchr("-+ #0'I", *f)) f++;
      for (int part = 0; part < 2; part++) {
        if (part && *f != '.') break;
        if (part) f++;
        if (*f != '*') {
          f = __ftl_x_digits(f, &n);
          continue;
        }
        q = __ftl_x_digits(++f, &n);
        long at = *q == '$' && n > 0 ? (f = q + 1, n - 1) : next++;
        if (at >= cap) return -1;
        kinds[at] = 1;
        if (at >= count) count = at + 1;
      }
    }
    while (*f && strchr("hlLqjztZmw", *f)) {
      if (*f == 'm' && !scan) break;
      big |= *f == 'L';
      if (*f++ == 'w') f = __ftl_x_digits(f + (*f == 'f'), &n);
    }
#if defined(__APPLE__)
    big = 0;  // (long double is double)
#endif
    char c = *f;
    if (!c) break;
    f++;
    if (scan && c == '[') {
      f += *f == '^';
      f += *f == ']';
      while (*f && *f != ']') f++;
      f += *f == ']';
    }
    if (c == '%' || skip || (c == 'm' && !scan)) continue;
    if (!scan && strchr("aAeEfFgG", c)) kind = big ? 3 : 2;
#if defined(__aarch64__)
    if (scan && big && strchr("aAeEfFgG", c)) kind = 4;
#endif
    if (!numbered) pos = next++;
    if (pos >= cap) return -1;
    kinds[pos] = (unsigned char)kind;
    if (pos >= count) count = pos + 1;
  }
  return count;
}
// The runtime's printf and scanf read slots: fills them (room: 256 words) from a cursor, as the format says.
char* __ftl_x_va_plain(const char* f, char* ap, int scan, long* room) {
  if (!((unsigned long)ap >> 63)) return ap;
  unsigned char kinds[128] = {0};
#if defined(__aarch64__)
  void* tmp[5];
#else
  void* tmp[3];
#endif
  long n = __ftl_x_kinds(f, scan, kinds, 128), at = 0;
  if (n < 0) __builtin_trap();
  for (long k = 0; k < n; k++) {
    int kind = kinds[k] ? kinds[k] : 1;
#if defined(__aarch64__)
    if (kind == 4) {
      // (the caller may be gcc's code, whose long double has 128 bits, or ftlc's)
      static const char text[] =
          "ftlc: scanf called by another compiler's code or through a pointer can't read a long double\n";
      __builtin_syscall(__FTL_NR_write, 2, (long)text, (long)sizeof text - 1);
      __builtin_trap();
    }
    int each = kind == 3 ? 16 : 8;
    long* p =
        (long*)__ftl_x_va_next(&ap, kind == 1 ? 1 : 2, kind == 1 ? 0 : 1 | each << 8, each, 8, tmp, kind == 3 ? 6 : 0);
    room[at++] = p[0];  // (ftlc's long double is a double here)
#else
    long* p = (long*)__ftl_x_va_next(&ap, kind == 3 ? 0 : kind, 0, kind == 3 ? 16 : 8, 8, tmp, kind == 3 ? 2 : 0);
    room[at++] = p[0];
    if (kind == 3) room[at++] = p[1];
#endif
  }
  return (char*)room;
}
#if defined(__APPLE__)
char* __ftl_x_va_c(void* list, long* b) { return __ftl_x_cursor((unsigned long)list); }
#elif defined(__aarch64__)
// C's own va_list, as a cursor over a copy (26 words).
char* __ftl_x_va_c(void* list, long* b) {
  struct { long *stack, *gp_end, *fp_end; int gp, fp; }* c = list;
  long gp = c->gp < 0 ? 8 + c->gp / 8 : 8, fp = c->fp < 0 ? 8 + c->fp / 16 : 8;
  for (long k = gp; k < 8; k++) b[k] = c->gp_end[k - 8];
  for (long k = 2 * fp; k < 16; k++) b[8 + k] = c->fp_end[k - 16];
  b[25] = (long)c->stack;
  return __ftl_x_cursor(b, (unsigned long)gp, (unsigned long)fp, 0);
}
#else
// SysV's own va_list, as a cursor over a copy (25 words).
char* __ftl_x_va_c(void* list, long* b) {
  struct { unsigned int gp, fp; char* over; long* regs; }* c = list;
  unsigned long gp = c->gp / 8, sse = c->fp < 48 ? 0 : (c->fp - 48) / 16;
  if (gp > 6) gp = 6;
  if (sse > 8) sse = 8;
  for (unsigned long k = gp; k < 6; k++) b[k] = c->regs[k];
  for (unsigned long k = 6 + 2 * sse; k < 22; k++) b[k] = c->regs[k];
  b[24] = (long)c->over;
  return __ftl_x_cursor(b, gp, sse, 0);
}
#endif
