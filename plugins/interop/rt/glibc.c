// Names that C code compiled by other compilers against glibc refers to. __ftl_x_c_NAME is exported as NAME.
// The words of __ftl_x_va_c's copy of a va_list.
#if defined(__aarch64__)
#define __FTL_X_VA_WORDS 26
#else
#define __FTL_X_VA_WORDS 25
#endif
// The v* functions take SysV's va_list; libraries made by ftlc use the runtime's own under another name.
int __ftl_x_c_vprintf(const char* f, void* ap) {
  long b[__FTL_X_VA_WORDS];
  return vprintf(f, __ftl_x_va_c(ap, b));
}
int __ftl_x_c_vfprintf(FILE* fp, const char* f, void* ap) {
  long b[__FTL_X_VA_WORDS];
  return vfprintf(fp, f, __ftl_x_va_c(ap, b));
}
int __ftl_x_c_vsprintf(char* s, const char* f, void* ap) {
  long b[__FTL_X_VA_WORDS];
  return vsprintf(s, f, __ftl_x_va_c(ap, b));
}
int __ftl_x_c_vsnprintf(char* s, unsigned long n, const char* f, void* ap) {
  long b[__FTL_X_VA_WORDS];
  return vsnprintf(s, n, f, __ftl_x_va_c(ap, b));
}
int __ftl_x_c_vasprintf(char** s, const char* f, void* ap) {
  long b[__FTL_X_VA_WORDS];
  return vasprintf(s, f, __ftl_x_va_c(ap, b));
}
int __ftl_x_c_vdprintf(int fd, const char* f, void* ap) {
  long b[__FTL_X_VA_WORDS];
  return vdprintf(fd, f, __ftl_x_va_c(ap, b));
}
int __ftl_x_c_vscanf(const char* f, void* ap) {
  long b[__FTL_X_VA_WORDS];
  return vscanf(f, __ftl_x_va_c(ap, b));
}
int __ftl_x_c_vsscanf(const char* s, const char* f, void* ap) {
  long b[__FTL_X_VA_WORDS];
  return vsscanf(s, f, __ftl_x_va_c(ap, b));
}
int __ftl_x_c_vfscanf(FILE* fp, const char* f, void* ap) {
  long b[__FTL_X_VA_WORDS];
  return vfscanf(fp, f, __ftl_x_va_c(ap, b));
}
int __ftl_x_c_vwprintf(const int* f, void* ap) {
  long b[__FTL_X_VA_WORDS];
  return vwprintf(f, __ftl_x_va_c(ap, b));
}
int __ftl_x_c_vfwprintf(FILE* fp, const int* f, void* ap) {
  long b[__FTL_X_VA_WORDS];
  return vfwprintf(fp, f, __ftl_x_va_c(ap, b));
}
int __ftl_x_c_vswprintf(int* s, unsigned long n, const int* f, void* ap) {
  long b[__FTL_X_VA_WORDS];
  return vswprintf(s, n, f, __ftl_x_va_c(ap, b));
}
int __ftl_x_c_vwscanf(const int* f, void* ap) {
  long b[__FTL_X_VA_WORDS];
  return vwscanf(f, __ftl_x_va_c(ap, b));
}
int __ftl_x_c_vswscanf(const int* s, const int* f, void* ap) {
  long b[__FTL_X_VA_WORDS];
  return vswscanf(s, f, __ftl_x_va_c(ap, b));
}
int __ftl_x_c_vfwscanf(FILE* fp, const int* f, void* ap) {
  long b[__FTL_X_VA_WORDS];
  return vfwscanf(fp, f, __ftl_x_va_c(ap, b));
}
int __ftl_x_c___vsnprintf_chk(char* s, unsigned long n, int flag, unsigned long os, const char* f, void* ap) {
  long b[__FTL_X_VA_WORDS];
  return __vsnprintf_chk(s, n, flag, os, f, __ftl_x_va_c(ap, b));
}
int __ftl_x_c___vsprintf_chk(char* s, int flag, unsigned long os, const char* f, void* ap) {
  long b[__FTL_X_VA_WORDS];
  return __vsprintf_chk(s, flag, os, f, __ftl_x_va_c(ap, b));
}
int __ftl_x_c___vprintf_chk(int flag, const char* f, void* ap) {
  long b[__FTL_X_VA_WORDS];
  return __vprintf_chk(flag, f, __ftl_x_va_c(ap, b));
}
int __ftl_x_c___vfprintf_chk(FILE* fp, int flag, const char* f, void* ap) {
  long b[__FTL_X_VA_WORDS];
  return __vfprintf_chk(fp, flag, f, __ftl_x_va_c(ap, b));
}
void __ftl_x_c_vsyslog(int pri, const char* f, void* ap) {
  long b[__FTL_X_VA_WORDS];
  vsyslog(pri, f, __ftl_x_va_c(ap, b));
}
int __ftl_x_c___isoc99_vscanf(const char* f, void* ap) {
  long b[__FTL_X_VA_WORDS];
  return vscanf(f, __ftl_x_va_c(ap, b));
}
int __ftl_x_c___isoc99_scanf(const char* f, ...) {
  va_list ap;
  va_start(ap, f);
  return vscanf(f, ap);
}
int __ftl_x_c___isoc99_vsscanf(const char* s, const char* f, void* ap) {
  long b[__FTL_X_VA_WORDS];
  return vsscanf(s, f, __ftl_x_va_c(ap, b));
}
int __ftl_x_c___isoc99_sscanf(const char* s, const char* f, ...) {
  va_list ap;
  va_start(ap, f);
  return vsscanf(s, f, ap);
}
int __ftl_x_c___isoc99_vfscanf(FILE* fp, const char* f, void* ap) {
  long b[__FTL_X_VA_WORDS];
  return vfscanf(fp, f, __ftl_x_va_c(ap, b));
}
int __ftl_x_c___isoc99_fscanf(FILE* fp, const char* f, ...) {
  va_list ap;
  va_start(ap, f);
  return vfscanf(fp, f, ap);
}
int __ftl_x_c___isoc23_vscanf(const char* f, void* ap) {
  long b[__FTL_X_VA_WORDS];
  return vscanf(f, __ftl_x_va_c(ap, b));
}
int __ftl_x_c___isoc23_scanf(const char* f, ...) {
  va_list ap;
  va_start(ap, f);
  return vscanf(f, ap);
}
int __ftl_x_c___isoc23_vsscanf(const char* s, const char* f, void* ap) {
  long b[__FTL_X_VA_WORDS];
  return vsscanf(s, f, __ftl_x_va_c(ap, b));
}
int __ftl_x_c___isoc23_sscanf(const char* s, const char* f, ...) {
  va_list ap;
  va_start(ap, f);
  return vsscanf(s, f, ap);
}
int __ftl_x_c___isoc23_vfscanf(FILE* fp, const char* f, void* ap) {
  long b[__FTL_X_VA_WORDS];
  return vfscanf(fp, f, __ftl_x_va_c(ap, b));
}
int __ftl_x_c___isoc23_fscanf(FILE* fp, const char* f, ...) {
  va_list ap;
  va_start(ap, f);
  return vfscanf(fp, f, ap);
}
long __ftl_x_c___isoc23_strtol(const char* s, char** end, int base) { return strtol(s, end, base); }
long long __ftl_x_c___isoc23_strtoll(const char* s, char** end, int base) { return strtoll(s, end, base); }
unsigned long __ftl_x_c___isoc23_strtoul(const char* s, char** end, int base) { return strtoul(s, end, base); }
unsigned long long __ftl_x_c___isoc23_strtoull(const char* s, char** end, int base) { return strtoull(s, end, base); }
int* __ftl_x_c___errno_location(void) { return &errno; }
void __ftl_x_c___assert_fail(const char* what, const char* file, unsigned int line, const char* fn) {
  fflush(0);
  fprintf(stderr, "%s:%u: %s: Assertion '%s' failed.\n", file, line, fn ? fn : "?", what);
  abort();
}
static unsigned short __ftl_x_ctype[384];
static const unsigned short* __ftl_x_ctype_p;
static int __ftl_x_lower[384];
static const int* __ftl_x_lower_p;
static int __ftl_x_upper[384];
static const int* __ftl_x_upper_p;
const unsigned short** __ftl_x_c___ctype_b_loc(void) {
  if (!__ftl_x_ctype_p) {
    for (int c = 0; c < 128; c++)
        __ftl_x_ctype[c + 128] = (unsigned short)((isupper(c) ? 0x100 : 0) | (islower(c) ? 0x200 : 0)
            | (isalpha(c) ? 0x400 : 0) | (isdigit(c) ? 0x800 : 0) | (isxdigit(c) ? 0x1000 : 0)
            | (isspace(c) ? 0x2000 : 0) | (isprint(c) ? 0x4000 : 0) | (isgraph(c) ? 0x8000 : 0)
            | (c == ' ' || c == '\t' ? 1 : 0) | (iscntrl(c) ? 2 : 0) | (ispunct(c) ? 4 : 0) | (isalnum(c) ? 8 : 0));
    __ftl_x_ctype_p = __ftl_x_ctype + 128;
  }
  return &__ftl_x_ctype_p;
}
const int** __ftl_x_c___ctype_tolower_loc(void) {
  if (!__ftl_x_lower_p) {
    for (int c = -128; c < 256; c++) __ftl_x_lower[c + 128] = c >= 'A' && c <= 'Z' ? c + 32 : c;
    __ftl_x_lower_p = __ftl_x_lower + 128;
  }
  return &__ftl_x_lower_p;
}
const int** __ftl_x_c___ctype_toupper_loc(void) {
  if (!__ftl_x_upper_p) {
    for (int c = -128; c < 256; c++) __ftl_x_upper[c + 128] = c >= 'a' && c <= 'z' ? c - 32 : c;
    __ftl_x_upper_p = __ftl_x_upper + 128;
  }
  return &__ftl_x_upper_p;
}
int __ftl_x_c_open64(const char* p, int flags, ...) {
  va_list ap;
  va_start(ap, flags);
  return open(p, flags, va_arg(ap, int));
}
int __ftl_x_c_fcntl64(int fd, int cmd, ...) {
  va_list ap;
  va_start(ap, cmd);
  return fcntl(fd, cmd, va_arg(ap, long));
}
int __ftl_x_c_stat64(const char* p, struct stat* s) { return stat(p, s); }
int __ftl_x_c_lstat64(const char* p, struct stat* s) { return lstat(p, s); }
int __ftl_x_c_fstat64(int fd, struct stat* s) { return fstat(fd, s); }
long __ftl_x_c_lseek64(int fd, long at, int whence) { return lseek(fd, at, whence); }
int __ftl_x_c_ftruncate64(int fd, long size) { return ftruncate(fd, size); }
long __ftl_x_c_pread64(int fd, void* p, unsigned long n, long at) { return pread(fd, p, n, at); }
long __ftl_x_c_pwrite64(int fd, const void* p, unsigned long n, long at) { return pwrite(fd, p, n, at); }
void* __ftl_x_c_mmap64(void* p, unsigned long n, int prot, int flags, int fd, long at) {
    return mmap(p, n, prot, flags, fd, at);
}
