// The runtime on top of the system's libc (--libc=system).
// __ftl_x_g_NAME is the system's NAME. __ftl_x_s_NAME takes the place of the runtime's own NAME. All other public names
// used here are the system's too (plugins/interop/calls/system.cpp decides which).
void __ftl_x_n_trap(void) { __builtin_trap(); }  // (-nostdlib: a pure virtual function)
void __ftl_x_n_exit(int code) {  // (-nostdlib)
  for (;;) __builtin_syscall(__FTL_NR_exit_group, code);
}
#if !defined(__APPLE__) && !defined(__ftl_windows__)
int __ftl_x_g___libc_start_main(
    void* main, int argc, char** argv, void* init, void* fini, void* rtld_fini, void* stack_end);
int* __ftl_x_g___errno_location(void);
int* __ftl_x_g___h_errno_location(void);
void* __ftl_x_g___tls_get_addr(void* slot);
int __ftl_x_g___cxa_atexit(void (*f)(void*), void* arg, void* dso);
int __ftl_x_g___cxa_at_quick_exit(void (*f)(void*), void* dso);
int __ftl_x_g___register_atfork(void (*pre)(void), void (*parent)(void), void (*child)(void), void* dso);
int __ftl_x_g___cxa_thread_atexit_impl(void (*f)(void*), void* arg, void* dso);
unsigned long __ftl_x_g___ctype_get_mb_cur_max(void);
unsigned long __ftl_x_g_getauxval(unsigned long type);
int __ftl_x_g_pthread_create(unsigned long* t, const void* attr, void* (*f)(void*), void* arg);
void __ftl_x_g_pthread_exit(void* r);
int __ftl_x_g_vfprintf(FILE* fp, const char* f, void* list);
int __ftl_x_g_vfscanf(FILE* fp, const char* f, void* list);
int __ftl_x_g_vfwprintf(FILE* fp, const wchar_t* f, void* list);
int __ftl_x_g_vfwscanf(FILE* fp, const wchar_t* f, void* list);
void __ftl_x_g_vsyslog(int priority, const char* f, void* list);
int __ftl_x_g_vdprintf(int fd, const char* f, void* list);
int __ftl_x_g_vsprintf(char* s, const char* f, void* list);
int __ftl_x_g_vsnprintf(char* s, unsigned long n, const char* f, void* list);
int __ftl_x_g_vasprintf(char** s, const char* f, void* list);
int __ftl_x_g_vsscanf(const char* s, const char* f, void* list);
int __ftl_x_g_vswprintf(wchar_t* s, unsigned long n, const wchar_t* f, void* list);
int __ftl_x_g_vswscanf(const wchar_t* s, const wchar_t* f, void* list);
void __ftl_x_g_vwarn(const char* f, void* list);
void __ftl_x_g_vwarnx(const char* f, void* list);
void __ftl_x_g_verr(int code, const char* f, void* list);
void __ftl_x_g_verrx(int code, const char* f, void* list);

// Start and end.
void __ftl_x_s_begin(void* main, long* sp, void* rtld_fini) {
  __ftl_x_g___libc_start_main(main, (int)sp[0], (char**)(sp + 1), 0, 0, rtld_fini, sp);
}
static pthread_key_t __ftl_x_tls_key;
static void __ftl_x_tls_end(void* p) {
  __ftl_tls_fini();
  __ftl_free_later(0);
}
FILE* __ftl_x_cout;  // std::cout's stream: the one stdout named at the start, as with gcc
void __ftl_x_s_start(void) {
  if (__ftl_threaded) return;  // (a .o file's library variables are made before the rest: PluginParser::init_std)
  __ftl_x_cout = stdout;
  __ftl_threaded = 1;  // (another module may start threads at any time)
  pthread_key_create(&__ftl_x_tls_key, __ftl_x_tls_end);
}
// Called where a thread makes the module's thread-locals. (A thread may come from another module: __ftl_x_run sets it
// only for this one's.)
void __ftl_x_s_thread_tls(void) {
  if (__ftl_gettid() != getpid()) pthread_setspecific(__ftl_x_tls_key, (void*)1);
}
// The main thread's thread-locals are destroyed before any exit handler runs.
// (The last argument names the module by an address in it; glibc crashes if the first one it ever gets is null.)
void __ftl_x_s_main_tls(void (*f)(void)) { __ftl_x_g___cxa_thread_atexit_impl((void (*)(void*))f, 0, (void*)f); }
void __ftl_x_s___ftl_exit(int code) { exit(code); }
int __ftl_x_s_atexit(void (*f)(void)) { return __ftl_x_g___cxa_atexit((void (*)(void*))f, 0, 0); }
int __ftl_x_s_at_quick_exit(void (*f)(void)) { return __ftl_x_g___cxa_at_quick_exit((void (*)(void*))f, 0); }
int __ftl_x_s_pthread_atfork(void (*pre)(void), void (*parent)(void), void (*child)(void)) {
  return __ftl_x_g___register_atfork(pre, parent, child, 0);
}
unsigned long __ftl_x_s___ftl_mb_cur_max(void) { return __ftl_x_g___ctype_get_mb_cur_max(); }
unsigned long __ftl_x_s___ftl_auxval(unsigned long type) { return __ftl_x_g_getauxval(type); }

// Threads: a handle of the runtime is the system's pthread_t.
void (*__ftl_x_thread_begin)(void);  // (set by --own=memory)
struct __ftl_x_job { void* (*fn)(void*); void* arg; int c11; };
static void* __ftl_x_run(void* p) {
  struct __ftl_x_job j = *(struct __ftl_x_job*)p;
  free(p);
  if (__ftl_x_thread_begin) __ftl_x_thread_begin();
  pthread_setspecific(__ftl_x_tls_key, (void*)1);
  __ftl_tls_init();
  return j.c11 ? (void*)(long)((int (*)(void*))j.fn)(j.arg) : j.fn(j.arg);
}
static int __ftl_x_spawn(unsigned long* t, const void* attr, void* (*fn)(void*), void* arg, int c11) {
  struct __ftl_x_job* j = (struct __ftl_x_job*)malloc(sizeof *j);
  if (!j) return 11;
  j->fn = fn, j->arg = arg, j->c11 = c11;
  int r = __ftl_x_g_pthread_create(t, attr, __ftl_x_run, j);
  if (r) free(j);
  return r;
}
int __ftl_x_s_pthread_create(unsigned long* t, const pthread_attr_t* a, void* (*f)(void*), void* arg) {
  return __ftl_x_spawn(t, a, f, arg, 0);
}
int __ftl_x_s_thrd_create(unsigned long* t, int (*f)(void*), void* arg) {
  int r = __ftl_x_spawn(t, 0, (void* (*)(void*))f, arg, 1);
  return r == 0 ? 0 : r == 12 ? 3 : 2;
}
struct __ftl_thread* __ftl_x_s___ftl_thread_create(void* (*fn)(void*), void* arg, long stack, unsigned long* out) {
  unsigned long t;
  pthread_attr_t a;
  if (stack) pthread_attr_init(&a), pthread_attr_setstacksize(&a, (unsigned long)stack);
  int r = __ftl_x_spawn(&t, stack ? &a : 0, fn, arg, 0);
  if (stack) pthread_attr_destroy(&a);
  if (r) return 0;
  if (out) *out = t;
  return (struct __ftl_thread*)t;
}
void* __ftl_x_s___ftl_thread_join(struct __ftl_thread* t) {
  void* r = 0;
  pthread_join((unsigned long)t, &r);
  return r;
}
void __ftl_x_s___ftl_thread_detach(struct __ftl_thread* t) { pthread_detach((unsigned long)t); }
void __ftl_x_s___ftl_thread_exit(void* r) { __ftl_x_g_pthread_exit(r); }
#if defined(__aarch64__)
void __ftl_x_other_long_double(void);
// Before a call of f, whose type shares a long double in memory (PluginParser::check_long_double).
void __ftl_x_s_same_long_double(void* f) {
  static void* last;
  Dl_info its, ours;
  if (f == last) return;
  if (dladdr(f, &its) && dladdr(&last, &ours) && its.dli_fbase != ours.dli_fbase) __ftl_x_other_long_double();
  last = f;
}
#endif
void __ftl_x_s_pthread_exit(void* r) {
  __ftl_cleanup_unwind();
  __ftl_x_g_pthread_exit(r);
}

#endif

// Output of the runtime itself (std::cout) goes through the system's stdout, and keeps nothing back.
extern FILE* __ftl_x_cout;
static FILE* __ftl_x_co(void) { return __ftl_x_cout ? __ftl_x_cout : stdout; }
int __ftl_x_s___ftl_stdout_is_tty(void) { return 1; }
int __ftl_x_s___ftl_sync_eager(void) { return 1; }
void __ftl_x_s___ftl_put_buf(const char* s, long n) {
  if ((long)fwrite(s, 1, (unsigned long)n, __ftl_x_co()) < n) __ftl_std_err |= 2;
}
void __ftl_x_s___ftl_flush_raw(void) { fflush(__ftl_x_co()); }
void __ftl_x_s___ftl_flush(void) { fflush(__ftl_x_co()); }
void __ftl_x_s___ftl_flush_synced(void) { fflush(__ftl_x_co()); }
void __ftl_x_s___ftl_before_stderr(void) {}
long __ftl_x_s___ftl_fd_write(FILE* fp, const char* p, long n) { return (long)fwrite(p, 1, (unsigned long)n, fp); }
int __ftl_x_s___ftl_fd_write_nl(FILE* fp, const char* s, long n) {
  flockfile(fp);
  int ok = (long)fwrite(s, 1, (unsigned long)n, fp) == n && fputc('\n', fp) >= 0;
  funlockfile(fp);
  return ok;
}
long __ftl_x_s___ftl_fputwn(const int* s, long n, FILE* fp) {
  for (long i = 0; i < n; i++)
    if (fputwc((wchar_t)s[i], fp) == (wint_t)-1) return -1;
  return n;
}
// std::cin: one character at a time, so that the system's functions find the rest.
int __ftl_x_s___ftl_getc(void) {
  if (__ftl_ipos == __ftl_ilen) {
    int c = -1;
    if (!__ftl_ieof && !__ftl_isrc) c = getc(stdin);
    if (c < 0) {
      __ftl_ieof = 1;
      __ftl_eof_hits++;
      return -1;
    }
    __ftl_ibuf[0] = __ftl_ilen ? __ftl_ibuf[__ftl_ilen - 1] : 0;
    __ftl_ibuf[1] = (char)c;
    __ftl_idrop += __ftl_ilen - 1;
    __ftl_ilen = 2;
    __ftl_ipos = 1;
  }
  return (unsigned char)(__ftl_isrc ? __ftl_isrc : __ftl_ibuf)[__ftl_ipos++];
}
// (std::fpos_t of FTLC's <cstdio> is a number)
int __ftl_x_s_fgetpos(FILE* fp, void* pos) {
  long at = ftell(fp);
  if (at < 0) return -1;
  *(long*)pos = at;
  return 0;
}
int __ftl_x_s_fsetpos(FILE* fp, const void* pos) { return fseek(fp, *(const long*)pos, 0); }

#if !defined(__APPLE__) && !defined(__ftl_windows__)
// The system's v* functions get a va_list whose registers are used up: the rest are the 8-byte slots of ftlc.
#if defined(__aarch64__)
// Its long doubles have 128 bits. Where scanf is to put one it gets a place here first: quads, with an old value that
// no number has.
struct __ftl_x_list { void *over, *gp_end, *fp_end; int gp, fp; long quads[32]; long double* to[16]; int n; };
#define __FTL_X_ROOM _Alignas(16) long room[258]; _Alignas(16) struct __ftl_x_list l; l.n = 0
#define __FTL_X_SCANNED(call) int r = call; __ftl_x_scanned(&l); return r
static void __ftl_x_scanned(struct __ftl_x_list* l) {
  for (int k = 0; k < l->n; k++)
    if (l->quads[2 * k] != 0x66746c63 || l->quads[2 * k + 1] != -1) *l->to[k] = __ftl_x_from_quad(&l->quads[2 * k]);
}
static void* __ftl_x_sysv(struct __ftl_x_list* l, const char* f, char* ap, int scan, long* room) {
  unsigned char kinds[128] = {0};
  void* tmp[5];
  long n = __ftl_x_kinds(f, scan, kinds, 128), at = 0;
  if (n < 0) __builtin_trap();
  for (long k = 0; k < n; k++) {
    int fp = kinds[k] == 2 || kinds[k] == 3, big = kinds[k] == 3, each = big ? 16 : 8;
    void* p = __ftl_x_va_next(&ap, fp ? 2 : 1, fp ? 1 | each << 8 : 0, each, 8, tmp, big ? 6 : 0);
    if (big) {
      at += at & 1;
      __ftl_x_to_quad(room + at, *(long double*)p);
      at += 2;
      continue;
    }
    room[at] = *(long*)p;
    if (kinds[k] == 4) {
      if (l->n == 16) __builtin_trap();
      long* q = &l->quads[2 * l->n];
      l->to[l->n++] = (long double*)room[at];
      q[0] = 0x66746c63, q[1] = -1;
      room[at] = (long)q;
    }
    at++;
  }
  l->over = room, l->gp_end = l->fp_end = 0, l->gp = l->fp = 0;
  return l;
}
#else
struct __ftl_x_list { unsigned int gp, fp; void* over; void* regs; };
#define __FTL_X_ROOM _Alignas(16) long room[258]; struct __ftl_x_list l = {48, 176, 0, 0}
#define __FTL_X_SCANNED(call) return call
static void* __ftl_x_sysv(struct __ftl_x_list* l, const char* f, char* ap, int scan, long* room) {
  unsigned char kinds[128] = {0};
  void* tmp[3];
  long n = __ftl_x_kinds(f, scan, kinds, 128), at = 0;
  if (n < 0) __builtin_trap();
  for (long k = 0; k < n; k++) {
    int kind = kinds[k] ? kinds[k] : 1, big = kind == 3;
    long* p = (long*)__ftl_x_va_next(&ap, big ? 0 : kind, 0, big ? 16 : 8, big ? 16 : 8, tmp, big ? 2 : 0);
    if (big) at += at & 1;
    room[at++] = p[0];
    if (big) room[at++] = p[1];
  }
  l->over = room;
  return l;
}
#endif
static void* __ftl_x_sysv_wide(struct __ftl_x_list* l, const wchar_t* f, char* ap, int scan, long* room) {
  char narrow[1024];
  long n = 0;
  for (; f[n]; n++) {
    if (n == 1023) __builtin_trap();
    narrow[n] = f[n] < 128 ? (char)f[n] : '_';
  }
  narrow[n] = 0;
  return __ftl_x_sysv(l, narrow, ap, scan, room);
}
int __ftl_x_s_vfprintf(FILE* fp, const char* f, va_list ap) {
    __FTL_X_ROOM;
    return __ftl_x_g_vfprintf(fp, f, __ftl_x_sysv(&l, f, ap, 0, room));
}
int __ftl_x_s___ftl_vfprintf(FILE* fp, const char* f, va_list ap) { return __ftl_x_s_vfprintf(fp, f, ap); }
int __ftl_x_s_vprintf(const char* f, va_list ap) { return __ftl_x_s_vfprintf(stdout, f, ap); }
int __ftl_x_s_vfscanf(FILE* fp, const char* f, va_list ap) {
    __FTL_X_ROOM;
    __FTL_X_SCANNED(__ftl_x_g_vfscanf(fp, f, __ftl_x_sysv(&l, f, ap, 1, room)));
}
int __ftl_x_s_vscanf(const char* f, va_list ap) { return __ftl_x_s_vfscanf(stdin, f, ap); }
int __ftl_x_s_vfwprintf(FILE* fp, const wchar_t* f, va_list ap) {
    __FTL_X_ROOM;
    return __ftl_x_g_vfwprintf(fp, f, __ftl_x_sysv_wide(&l, f, ap, 0, room));
}
int __ftl_x_s_vwprintf(const wchar_t* f, va_list ap) { return __ftl_x_s_vfwprintf(stdout, f, ap); }
int __ftl_x_s_wprintf(const wchar_t* f, ...) {
  va_list ap;
  va_start(ap, f);
  return __ftl_x_s_vfwprintf(stdout, f, ap);
}
int __ftl_x_s_vfwscanf(FILE* fp, const wchar_t* f, va_list ap) {
    __FTL_X_ROOM;
    __FTL_X_SCANNED(__ftl_x_g_vfwscanf(fp, f, __ftl_x_sysv_wide(&l, f, ap, 1, room)));
}
int __ftl_x_s_vwscanf(const wchar_t* f, va_list ap) { return __ftl_x_s_vfwscanf(stdin, f, ap); }
int __ftl_x_s_wscanf(const wchar_t* f, ...) {
  va_list ap;
  va_start(ap, f);
  return __ftl_x_s_vfwscanf(stdin, f, ap);
}
void __ftl_x_s_vsyslog(int priority, const char* f, va_list ap) {
    __FTL_X_ROOM;
    __ftl_x_g_vsyslog(priority, f, __ftl_x_sysv(&l, f, ap, 0, room));
}
int __ftl_x_s_vdprintf(int fd, const char* f, va_list ap) {
    __FTL_X_ROOM;
    return __ftl_x_g_vdprintf(fd, f, __ftl_x_sysv(&l, f, ap, 0, room));
}
int __ftl_x_s_vsprintf(char* s, const char* f, va_list ap) {
    __FTL_X_ROOM;
    return __ftl_x_g_vsprintf(s, f, __ftl_x_sysv(&l, f, ap, 0, room));
}
int __ftl_x_s_vsnprintf(char* s, unsigned long n, const char* f, va_list ap) {
    __FTL_X_ROOM;
    return __ftl_x_g_vsnprintf(s, n, f, __ftl_x_sysv(&l, f, ap, 0, room));
}
int __ftl_x_s_vasprintf(char** s, const char* f, va_list ap) {
    __FTL_X_ROOM;
    return __ftl_x_g_vasprintf(s, f, __ftl_x_sysv(&l, f, ap, 0, room));
}
int __ftl_x_s_vsscanf(const char* s, const char* f, va_list ap) {
    __FTL_X_ROOM;
    __FTL_X_SCANNED(__ftl_x_g_vsscanf(s, f, __ftl_x_sysv(&l, f, ap, 1, room)));
}
int __ftl_x_s_vswprintf(wchar_t* s, unsigned long n, const wchar_t* f, va_list ap) {
    __FTL_X_ROOM;
    return __ftl_x_g_vswprintf(s, n, f, __ftl_x_sysv_wide(&l, f, ap, 0, room));
}
int __ftl_x_s_vswscanf(const wchar_t* s, const wchar_t* f, va_list ap) {
    __FTL_X_ROOM;
    __FTL_X_SCANNED(__ftl_x_g_vswscanf(s, f, __ftl_x_sysv_wide(&l, f, ap, 1, room)));
}
// (<err.h>: without a format only the error is named)
void __ftl_x_s_vwarn(const char* f, va_list ap) {
    __FTL_X_ROOM;
    __ftl_x_g_vwarn(f, f ? __ftl_x_sysv(&l, f, ap, 0, room) : 0);
}
void __ftl_x_s_vwarnx(const char* f, va_list ap) {
    __FTL_X_ROOM;
    __ftl_x_g_vwarnx(f, f ? __ftl_x_sysv(&l, f, ap, 0, room) : 0);
}
void __ftl_x_s_verr(int code, const char* f, va_list ap) {
    __FTL_X_ROOM;
    __ftl_x_g_verr(code, f, f ? __ftl_x_sysv(&l, f, ap, 0, room) : 0);
}
void __ftl_x_s_verrx(int code, const char* f, va_list ap) {
    __FTL_X_ROOM;
    __ftl_x_g_verrx(code, f, f ? __ftl_x_sysv(&l, f, ap, 0, room) : 0);
}
#endif
