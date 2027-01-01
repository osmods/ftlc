// Functions that stay the runtime's own with --libc=system (--own=NAMES). __ftl_x_o_NAME takes the place of NAME.
// See plugins/interop/calls/own.cpp.
int __ftl_x_g___register_atfork(void (*pre)(void), void (*parent)(void), void (*child)(void), void* dso);
extern void (*__ftl_x_thread_begin)(void);  // system.c

// The runtime makes the text; the system's fwrite writes it (__ftl_x_s___ftl_fd_write).
int __ftl_x_o_vfprintf(FILE* fp, const char* f, va_list ap) {
  long save[4];
  __ftl_fprint_open(save);
  __ftl_vformat_out(f, ap);
  return __ftl_fprint_close(save, fp);
}
int __ftl_x_o_vprintf(const char* f, va_list ap) { return __ftl_x_o_vfprintf(stdout, f, ap); }
int __ftl_x_o_fprintf(FILE* fp, const char* f, ...) {
  va_list ap;
  va_start(ap, f);
  return __ftl_x_o_vfprintf(fp, f, ap);
}
int __ftl_x_o_printf(const char* f, ...) {
  va_list ap;
  va_start(ap, f);
  return __ftl_x_o_vfprintf(stdout, f, ap);
}

// memory: the program's malloc serves the system's libraries too.
void* __ftl_x_o_valloc(unsigned long n) { return memalign(4096, n); }
void* __ftl_x_o_pvalloc(unsigned long n) { return memalign(4096, (n + 4095) & ~4095UL); }
pthread_key_t __ftl_x_o_key;
int __ftl_x_o_on;
void __ftl_x_o_thread_end(void* p) {
  __ftl_owner_exit();
  __ftl_spare_put_all_at_exit();
  for (int k = 0; k < 2; k++) {
    char* b = __ftl_big_cache[k];
    __ftl_big_cache[k] = 0;
    if (b) __builtin_syscall(__FTL_NR_munmap, (long)(b - 16), __ftl_big_size(b) + 16);
  }
}
struct __ftl_owner* __ftl_x_o_first(void) { return 0; }  // (gets the body of __ftl_me_get)
struct __ftl_owner* __ftl_x_o_me(void) {  // takes the place of __ftl_me_get: a thread takes its first memory
  struct __ftl_owner* o = __ftl_x_o_first();
  if (__ftl_x_o_on) pthread_setspecific(__ftl_x_o_key, (void*)1);
  return o;
}
void __ftl_x_o_begin(void) { pthread_setspecific(__ftl_x_o_key, (void*)1); }
void __ftl_x_o_lock(void) { __FTL_SPARE_LOCK(); }
void __ftl_x_o_unlock(void) { __FTL_SPARE_UNLOCK(); }
void __ftl_x_o_start(void) {
  __ftl_x_o_on = pthread_key_create(&__ftl_x_o_key, __ftl_x_o_thread_end) == 0;
  __ftl_x_thread_begin = __ftl_x_o_begin;
  __ftl_x_g___register_atfork(__ftl_x_o_lock, __ftl_x_o_unlock, __ftl_x_o_unlock, 0);
}
