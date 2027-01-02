#if defined(__ftl_windows__)
// What FTLC's own code, which is compiled in, needs of Microsoft's C library in an .obj file. The names are as in system.c.
// (long has 8 bytes here and 4 there: no function with a long is called.)
FILE* __ftl_x_g___acrt_iob_func(unsigned n);
int __ftl_x_g_atexit(void (*f)(void));
int __ftl_x_g___tlregdtor(void (*f)(void));
void __ftl_x_g__lock_file(FILE* fp);
void __ftl_x_g__unlock_file(FILE* fp);
int __ftl_x_g__fgetc_nolock(FILE* fp);
int __ftl_x_g__ungetc_nolock(int c, FILE* fp);
int __ftl_x_g__fputc_nolock(int c, FILE* fp);
unsigned long __ftl_x_g__fread_nolock(void* p, unsigned long size, unsigned long n, FILE* fp);
unsigned long __ftl_x_g__fwrite_nolock(const void* p, unsigned long size, unsigned long n, FILE* fp);
int __ftl_x_g__fflush_nolock(FILE* fp);
int __ftl_x_g__fileno(FILE* fp);
int __ftl_x_g__fseeki64(FILE* fp, long at, int from);
long __ftl_x_g__ftelli64(FILE* fp);
int __ftl_x_g_setvbuf(FILE* fp, char* b, int mode, unsigned long n);
void* __ftl_x_g__aligned_malloc(unsigned long n, unsigned long align);
void __ftl_x_g__aligned_free(void* p);
void* __ftl_x_g_malloc(unsigned long n);
void* __ftl_x_g_realloc(void* p, unsigned long n);
void __ftl_x_g_free(void* p);
unsigned long __ftl_x_g__msize(void* p);
int __ftl_x_g___stdio_common_vfprintf(unsigned long how, FILE* fp, const char* f, void* locale, void* list);
int __ftl_x_g___stdio_common_vfscanf(unsigned long how, FILE* fp, const char* f, void* locale, void* list);

FILE* __ftl_x_std[3];
FILE** __ftl_x_w_stdin(void) { return __ftl_x_std[0] = __ftl_x_g___acrt_iob_func(0), &__ftl_x_std[0]; }
FILE** __ftl_x_w_stdout(void) { return __ftl_x_std[1] = __ftl_x_g___acrt_iob_func(1), &__ftl_x_std[1]; }
FILE** __ftl_x_w_stderr(void) { return __ftl_x_std[2] = __ftl_x_g___acrt_iob_func(2), &__ftl_x_std[2]; }
FILE* __ftl_x_cout;  // std::cout's stream
void __ftl_x_s_start(void) {
  __ftl_x_cout = stdout;
  // (Windows gives each thread its thread-locals: FTLC's block of a thread has only its own fields)
  static long none[6];
  __ftl_tls_info[0] = __ftl_tls_info[1] = __ftl_tls_info[4] = 0, __ftl_tls_info[2] = (long)none;
  // (for the runtime's own messages, and for waiting)
  if (!__ftl_win_main_id) {
    __ftl_win_main_id = __k32_GetCurrentThreadId(), __ftl_win_sig_event = __k32_CreateEventW(0, 0, 0, 0);
    for (int i = 0; i < 3; i++) {
      void* h = __k32_GetStdHandle((unsigned)(-10 - i));
      if (h && h != (void*)-1L && !__ftl_win_fds[i].kind) __ftl_win_fds[i] = (struct __ftl_win_fd){h, __ftl_win_kind(h), 2, 0, 0};
    }
    if (__ftl_win_fd_end < 3) __ftl_win_fd_end = 3;
  }
  __ftl_threaded = 1;  // (another file may start threads at any time)
}
void __ftl_x_s___ftl_exit(int code) { exit(code); }
int __ftl_x_s_atexit(void (*f)(void)) { return __ftl_x_g_atexit(f); }

// Thread-locals: a thread runs what is registered here at its end, last first; the main thread in exit().
static void __ftl_x_tls_end(void) {
  __ftl_tls_fini();
  __ftl_free_later(0);
}
void __ftl_x_s_thread_tls(void) {  // (FTLC's own threads do it themselves)
  if (!__ftl_self_thread) __ftl_x_g___tlregdtor(__ftl_x_tls_end);
}
void __ftl_x_s_main_tls(void (*f)(void)) { __ftl_x_g___tlregdtor(f); }

// Memory with a larger alignment: Microsoft's free doesn't take it. So it is noted which addresses these are.
struct __ftl_x_aligned { struct __ftl_x_aligned* next; void* p; unsigned long n; };
struct __ftl_x_aligned* __ftl_x_alignments[256];
int __ftl_x_aligned_count;
int __ftl_x_aligned_lock;
static struct __ftl_x_aligned** __ftl_x_aligned_at(void* p) {
  struct __ftl_x_aligned** at = &__ftl_x_alignments[((unsigned long)p >> 5 ^ (unsigned long)p >> 13) & 255];
  while (*at && (*at)->p != p) at = &(*at)->next;
  return at;
}
static void __ftl_x_lock(void) { while (__FTL_XCHG4(&__ftl_x_aligned_lock, 1)) sched_yield(); }
static void __ftl_x_unlock(void) { __FTL_XCHG4(&__ftl_x_aligned_lock, 0); }
void* __ftl_x_s_aligned_alloc(unsigned long align, unsigned long n) {
  if (!align || align & (align - 1)) return 0;
  if (align <= 16) return __ftl_x_g_malloc(n ? n : 1);
  struct __ftl_x_aligned* a = (struct __ftl_x_aligned*)__ftl_x_g_malloc(sizeof *a);
  void* p = a ? __ftl_x_g__aligned_malloc(n ? n : 1, align) : 0;
  if (!p) return __ftl_x_g_free(a), (void*)0;
  a->p = p, a->n = n, a->next = 0;
  __ftl_x_lock();
  *__ftl_x_aligned_at(p) = a;
  __FTL_XADD4(&__ftl_x_aligned_count, 1);
  __ftl_x_unlock();
  return p;
}
void* __ftl_x_s_memalign(unsigned long align, unsigned long n) { return __ftl_x_s_aligned_alloc(align, n); }
int __ftl_x_s_posix_memalign(void** out, unsigned long align, unsigned long n) {
  if (!align || align & (align - 1) || align % sizeof(void*)) return 22;
  void* p = __ftl_x_s_aligned_alloc(align, n);
  return p ? *out = p, 0 : 12;
}
// The note on p, taken out of the table if OUT. Null: it has none.
static struct __ftl_x_aligned* __ftl_x_noted(void* p, int out) {
  if (!*(volatile int*)&__ftl_x_aligned_count || (unsigned long)p & 31) return 0;
  __ftl_x_lock();
  struct __ftl_x_aligned **at = __ftl_x_aligned_at(p), *a = *at;
  if (a && out) *at = a->next, __FTL_XADD4(&__ftl_x_aligned_count, -1);
  __ftl_x_unlock();
  return a;
}
void __ftl_x_s_free(void* p) {
  struct __ftl_x_aligned* a = __ftl_x_noted(p, 1);
  if (!a) return __ftl_x_g_free(p);
  __ftl_x_g_free(a), __ftl_x_g__aligned_free(p);
}
void* __ftl_x_s_realloc(void* p, unsigned long n) {
  struct __ftl_x_aligned* a = __ftl_x_noted(p, 0);
  if (!a) return __ftl_x_g_realloc(p, n);
  void* q = n ? __ftl_x_g_malloc(n) : 0;
  if (q) memcpy(q, p, a->n < n ? a->n : n);
  if (q || !n) __ftl_x_s_free(p);
  return q;
}
unsigned long __ftl_x_s_malloc_usable_size(void* p) {
  struct __ftl_x_aligned* a = p ? __ftl_x_noted(p, 0) : 0;
  return a ? a->n : p ? __ftl_x_g__msize(p) : 0;
}

// Files.
void __ftl_x_s_flockfile(FILE* fp) { __ftl_x_g__lock_file(fp); }
void __ftl_x_s_funlockfile(FILE* fp) { __ftl_x_g__unlock_file(fp); }
int __ftl_x_s_getc_unlocked(FILE* fp) { return __ftl_x_g__fgetc_nolock(fp); }
int __ftl_x_s_fgetc_unlocked(FILE* fp) { return __ftl_x_g__fgetc_nolock(fp); }
int __ftl_x_s_putc_unlocked(int c, FILE* fp) { return __ftl_x_g__fputc_nolock(c, fp); }
int __ftl_x_s_fputc_unlocked(int c, FILE* fp) { return __ftl_x_g__fputc_nolock(c, fp); }
unsigned long __ftl_x_s_fread_unlocked(void* p, unsigned long size, unsigned long n, FILE* fp) { return __ftl_x_g__fread_nolock(p, size, n, fp); }
unsigned long __ftl_x_s_fwrite_unlocked(const void* p, unsigned long size, unsigned long n, FILE* fp) { return __ftl_x_g__fwrite_nolock(p, size, n, fp); }
int __ftl_x_s_fflush_unlocked(FILE* fp) { return __ftl_x_g__fflush_nolock(fp); }
int __ftl_x_s_feof_unlocked(FILE* fp) { return feof(fp); }
int __ftl_x_s_ferror_unlocked(FILE* fp) { return ferror(fp); }
void __ftl_x_s_clearerr_unlocked(FILE* fp) { clearerr(fp); }
int __ftl_x_s_fileno(FILE* fp) { return __ftl_x_g__fileno(fp); }
int __ftl_x_s_getchar(void) { return getc(stdin); }
int __ftl_x_s_putchar(int c) { return putc(c, stdout); }
int __ftl_x_s_puts(const char* s) { return fputs(s, stdout) < 0 ? -1 : putc('\n', stdout); }
int __ftl_x_s_fseeko(FILE* fp, long at, int from) { return __ftl_x_g__fseeki64(fp, at, from); }
long __ftl_x_s_ftello(FILE* fp) { return __ftl_x_g__ftelli64(fp); }
int __ftl_x_s_fseek(FILE* fp, long at, int from) { return __ftl_x_g__fseeki64(fp, at, from); }
long __ftl_x_s_ftell(FILE* fp) { return __ftl_x_g__ftelli64(fp); }
int __ftl_x_s_setvbuf(FILE* fp, char* b, int mode, unsigned long n) {  // (Linux's _IOLBF is 1, _IONBF 2)
  return __ftl_x_g_setvbuf(fp, b, mode == 1 ? 0x40 : mode == 2 ? 4 : 0, mode == 2 ? 0 : n < 2 ? 4096 : n);
}
wint_t __ftl_x_s_fputwc(wchar_t c, FILE* fp) {  // (as FTLC's: UTF-8)
  unsigned u = (unsigned)c;
  char b[4];
  unsigned long n = u < 0x80 ? 1 : u < 0x800 ? 2 : u < 0x10000 ? 3 : 4;
  if (n == 1) b[0] = (char)u;
  else {
    for (unsigned long k = n; --k;) b[k] = (char)(0x80 | (u & 63)), u >>= 6;
    b[0] = (char)(0xf00 >> n | u);
  }
  return fwrite(b, 1, n, fp) == n ? (wint_t)c : (wint_t)-1;
}
// FTLC's va_list is Microsoft's: the address of slots of 8 bytes (with a mark, if others made it: va.c).
static void* __ftl_x_list(char* ap) { return (void*)((unsigned long)ap << 1 >> 1); }
int __ftl_x_s_vfprintf(FILE* fp, const char* f, va_list ap) { return __ftl_x_g___stdio_common_vfprintf(0, fp, f, 0, __ftl_x_list(ap)); }
int __ftl_x_s___ftl_vfprintf(FILE* fp, const char* f, va_list ap) { return __ftl_x_s_vfprintf(fp, f, ap); }
int __ftl_x_s_vprintf(const char* f, va_list ap) { return __ftl_x_s_vfprintf(stdout, f, ap); }
int __ftl_x_s_vfscanf(FILE* fp, const char* f, va_list ap) { return __ftl_x_g___stdio_common_vfscanf(0, fp, f, 0, __ftl_x_list(ap)); }
int __ftl_x_s_vscanf(const char* f, va_list ap) { return __ftl_x_s_vfscanf(stdin, f, ap); }
#endif
