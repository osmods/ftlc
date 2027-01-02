#if defined(__APPLE__)
// What FTLC's own code, which is compiled in, needs of macOS's C library. (The program itself has Apple's headers and
// calls the system's functions directly.) The names are as in system.c.
int __ftl_x_g___cxa_atexit(void (*f)(void*), void* arg, void* image);
void __ftl_x_g__tlv_atexit(void (*f)(void*), void* arg);
int __ftl_x_g_vfprintf(FILE* fp, const char* f, void* list);
int __ftl_x_g_vfscanf(FILE* fp, const char* f, void* list);

FILE* __ftl_x_cout;  // std::cout's stream: the one stdout named at the start
void __ftl_x_s_start(void) {
  __ftl_x_cout = stdout;
  __ftl_threaded = 1;  // (another file may start threads at any time)
}
void __ftl_x_s___ftl_exit(int code) { exit(code); }
int __ftl_x_s_atexit(void (*f)(void)) { return __ftl_x_g___cxa_atexit((void (*)(void*))f, 0, (void*)f); }

// Thread-locals. A thread runs what is registered here at its end, last first; the main thread in exit().
static void __ftl_x_tls_end(void* p) {
  __ftl_tls_fini();
  __ftl_free_later(0);
}
void __ftl_x_s_thread_tls(void) {  // (FTLC's own threads do it themselves)
  if (!__ftl_self_thread) __ftl_x_g__tlv_atexit(__ftl_x_tls_end, 0);
}
void __ftl_x_s_main_tls(void (*f)(void)) { __ftl_x_g__tlv_atexit((void (*)(void*))f, 0); }
// A thread of FTLC's library counts as ended when the thread-locals of all files are destroyed.
static void __ftl_x_thread_gone(void* t) {
  int* tid = &((struct __ftl_thread*)t)->tid;
  __FTL_XCHG4(tid, 0);
  __FTL_NR_futex((long)tid, 1, 0x7fffffff, 0, 0, 0);
}
void __ftl_x_s___ftl_host_thread(struct __ftl_thread* t) {
  __FTL_CAS4(&t->tid, -1, (int)__darwin_pthread_mach_thread_np(__darwin_pthread_self()));
  __ftl_x_g__tlv_atexit(__ftl_x_thread_gone, t);
}
long __ftl_x_s___FTL_NR_exit(long code, long, long, long, long, long) {
  if (code) __darwin__exit((int)code);
  __darwin_pthread_exit(0);
}

// FTLC's va_list is Apple's: the address of slots of 8 bytes (with a mark, if others made it: va.c).
static void* __ftl_x_list(char* ap) { return (void*)((unsigned long)ap << 1 >> 1); }
int __ftl_x_s_vfprintf(FILE* fp, const char* f, va_list ap) { return __ftl_x_g_vfprintf(fp, f, __ftl_x_list(ap)); }
int __ftl_x_s___ftl_vfprintf(FILE* fp, const char* f, va_list ap) { return __ftl_x_s_vfprintf(fp, f, ap); }
int __ftl_x_s_vprintf(const char* f, va_list ap) { return __ftl_x_s_vfprintf(stdout, f, ap); }
int __ftl_x_s_vfscanf(FILE* fp, const char* f, va_list ap) { return __ftl_x_g_vfscanf(fp, f, __ftl_x_list(ap)); }
int __ftl_x_s_vscanf(const char* f, va_list ap) { return __ftl_x_s_vfscanf(stdin, f, ap); }
#endif
