// ftlc-ext: programs that assign stdin, stdout or stderr (glibc allows it). Upstream's printf, puts, getchar, ... use descriptors
// 0 and 1 whatever the variables say. In such a program __ftl_x_a_NAME takes the place of NAME (ftlx/libc/assigned.cpp).
FILE* __ftl_x_a_out(void) { return stdout; }
FILE* __ftl_x_a_in(void) { return stdin; }
int __ftl_x_a_putchar(int c) { return fputc(c, stdout); }
int __ftl_x_a_puts(const char* s) {
  unsigned long n = strlen(s);
  if (!__ftl_fd_write_nl(stdout, s, (long)n)) return -1;
  return n < 0x7fffffffUL ? (int)n + 1 : 0x7fffffff;
}
int __ftl_x_a_vprintf(const char* f, va_list ap) { return vfprintf(stdout, f, ap); }
wint_t __ftl_x_a_putwchar(int c) { return fputwc(c, stdout); }
int __ftl_x_a_vwprintf(const int* f, va_list ap) { return vfwprintf(stdout, f, ap); }
int __ftl_x_a_wprintf(const int* f, ...) {
  va_list ap;
  va_start(ap, f);
  return vfwprintf(stdout, f, ap);
}
void __ftl_x_a_perror(const char* s) {
  const char* m = strerror(errno);
  int some = s && *s;
  fprintf(stderr, "%s%s%s\n", some ? s : "", some ? ": " : "", m);
}
int __ftl_x_a_getchar(void) { return getc(stdin); }
int __ftl_x_a_vscanf(const char* f, va_list ap) {
  if (__ftl_rf(stdin)) return vfscanf(stdin, f, ap);
  __FTL_SIN_RETURN(int, __ftl_vscan(f, ap))  // (vfscanf would call vscanf)
}
wint_t __ftl_x_a_getwchar(void) { return fgetwc(stdin); }
int __ftl_x_a_vwscanf(const int* f, va_list ap) { return vfwscanf(stdin, f, ap); }
int __ftl_x_a_wscanf(const int* f, ...) {
  va_list ap;
  va_start(ap, f);
  return vfwscanf(stdin, f, ap);
}
