// ftlc-ext: variable arguments of callers that follow SysV (code of other compilers).
// Nothing here may use the runtime's state: libraries for programs of other compilers contain it.
// A cursor is a va_list with bit 63 set: the address of the saved registers (6 general, 8 vector of 2 words, word 24: the
// stack arguments) and how many general registers, vector registers and stack words are used up.
static char* __ftl_x_cursor(long* b, unsigned long gp, unsigned long sse, unsigned long st) {
  if (st >= 4096) __builtin_trap();
  return (char*)(1UL << 63 | (unsigned long)b | (st & 7) | gp << 47 | sse << 50 | st >> 3 << 54);
}
char* __ftl_x_va_begin(long* b, long gp, long sse, long st) {
  return __ftl_x_cursor(b, (unsigned long)gp, (unsigned long)sse, (unsigned long)st);
}
// va_arg: where the next argument is. c0, c1: the SysV classes of its words (1 general, 2 vector, 3 upper half of a vector,
// both 0: memory). step: its size in ftlc's own slots. flags: 1 the caller wants a pointer to a pointer, 2 aligned to 16.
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
static const char* __ftl_x_digits(const char* f, long* n) {
  *n = 0;
  while (*f >= '0' && *f <= '9') *n = *n < 100000 ? *n * 10 + (*f - '0') : *n, f++;
  return f;
}
// The kinds of the arguments a format asks for: 1 general, 2 double, 3 long double. -1: more than cap.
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
  void* tmp[3];
  long n = __ftl_x_kinds(f, scan, kinds, 128), at = 0;
  if (n < 0) __builtin_trap();
  for (long k = 0; k < n; k++) {
    int kind = kinds[k] ? kinds[k] : 1;
    long* p = (long*)__ftl_x_va_next(&ap, kind == 3 ? 0 : kind, 0, kind == 3 ? 16 : 8, 8, tmp, kind == 3 ? 2 : 0);
    room[at++] = p[0];
    if (kind == 3) room[at++] = p[1];
  }
  return (char*)room;
}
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
