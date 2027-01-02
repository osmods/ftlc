// The loader for shared libraries. Part of the C runtime of a compiler with this plugin.
#if defined(__aarch64__)
enum {
  __ftl_x_r_abs = 257,
  __ftl_x_r_glob = 1025,
  __ftl_x_r_jump,
  __ftl_x_r_relative,
  __ftl_x_r_module,
  __ftl_x_r_offset,
  __ftl_x_r_thread,
  __ftl_x_r_descriptor,
  __ftl_x_r_choose
};
#define __FTL_X_MACHINE 0xb70003
#define __FTL_X_MACHINE_NAME "arm64"
#define __FTL_X_LOADER "ld-linux-aarch64.so.1"
#define __FTL_X_CACHE_FLAGS 0xa03
#define __FTL_X_PAGE ((unsigned long)__ftl_page_size())
// An ifunc's resolver gets what the processor can do: in a register, and with more in a table.
static char* __ftl_x_choose(char* resolver) {
  unsigned long table[3] = {sizeof table, getauxval(16), getauxval(26)};
  return ((char* (*)(unsigned long, unsigned long*))resolver)(table[1] | 1UL << 62, table);
}
#define __FTL_X_CHOOSE(resolver) __ftl_x_choose(resolver)
#else
enum {
  __ftl_x_r_abs = 1,
  __ftl_x_r_glob = 6,
  __ftl_x_r_jump,
  __ftl_x_r_relative,
  __ftl_x_r_module = 16,
  __ftl_x_r_offset,
  __ftl_x_r_thread,
  __ftl_x_r_choose = 37
};
#define __FTL_X_MACHINE 0x3e0003
#define __FTL_X_MACHINE_NAME "x86-64"
#define __FTL_X_LOADER "ld-linux-x86-64.so.2"
#define __FTL_X_CACHE_FLAGS 0x303
#define __FTL_X_PAGE 4096UL
#define __FTL_X_CHOOSE(resolver) ((char* (*)(void))(resolver))()
#endif
struct __ftl_x_sym { unsigned int name; unsigned char info, other; unsigned short section; unsigned long value, size; };
struct __ftl_x_rela { unsigned long at, info; long add; };
struct __ftl_x_ph { unsigned int type, flags; unsigned long off, addr, paddr, file, mem, align; };
struct __ftl_x_mod {
  struct __ftl_x_mod* next;
  char* base;
  char* path;
  const char* name;
  unsigned long dev, ino;
  char *low, *high;
  struct __ftl_x_sym* syms;
  const char* strs;
  unsigned int *hash, *gnu;
  long* dyn;
  struct __ftl_x_rela *rela, *plt;
  unsigned long nrela, nplt;
  unsigned long* relr;
  unsigned long nrelr;
  void (*init)(void);
  void (**inits)(int, char**, char**);
  void (*fini)(void);
  void (**finis)(void);
  long ninits, nfinis;
  const char* runpath;
  long tls_id;
  char* tls_image;
  unsigned long tls_file, tls_size, tls_align;
  void (*tls_init)(void);
  void (*tls_fini)(void);
  char *relro, *relro_end;
  struct __ftl_x_mod** deps;
  int ndeps, global, state, seen;
};
// Filled in by the linker: the distance to the dynamic section, this object's link-time address, the size of the
// program's thread-locals.
long __ftl_x_self[3] = {1, 1, 1};
static struct __ftl_x_mod __ftl_x_main;
static struct __ftl_x_mod* __ftl_x_last;
static long __ftl_x_ntls = 1;
static struct __ftl_x_mod** __ftl_x_tls_mods;
static long __ftl_x_tls_cap;
static int __ftl_x_walk;
static __thread char* __ftl_x_err;
static __thread char __ftl_x_err_text[512];
static __thread char** __ftl_x_dtv;
static __thread long __ftl_x_dtv_n;
static int __ftl_x_key_made;
static unsigned int __ftl_x_key;
static int __ftl_x_lock;
static int __ftl_x_owner;
static int __ftl_x_depth;

static void __ftl_x_enter(void) {
  int me = __ftl_gettid();
  if (__FTL_LOAD4(&__ftl_x_owner) != me) {
    while (__FTL_CAS4(&__ftl_x_lock, 0, 1) != 0) sched_yield();
    __FTL_STORE4(&__ftl_x_owner, me);
  }
  __ftl_x_depth++;
}
static void __ftl_x_leave(void) {
  if (--__ftl_x_depth) return;
  __FTL_STORE4(&__ftl_x_owner, 0);
  __FTL_STORE4(&__ftl_x_lock, 0);
}
// Keeps the first message.
static int __ftl_x_fail(const char* a, const char* b, const char* c) {
  if (__ftl_x_err) return 0;
  char* p = __ftl_x_err_text;
  char* end = p + sizeof __ftl_x_err_text - 1;
  const char* parts[3] = {a, b, c};
  for (int k = 0; k < 3; k++)
    for (const char* s = parts[k]; s && *s && p < end;) *p++ = *s++;
  *p = 0;
  __ftl_x_err = __ftl_x_err_text;
  return 0;
}

static unsigned int __ftl_x_gnu_hash(const char* s) {
  unsigned int h = 5381;
  for (; *s; s++) h = h * 33 + (unsigned char)*s;
  return h;
}
static unsigned int __ftl_x_sysv_hash(const char* s) {
  unsigned int h = 0;
  for (; *s; s++) {
    h = (h << 4) + (unsigned char)*s;
    unsigned int g = h & 0xf0000000u;
    h = (h ^ (g >> 24)) & ~g;
  }
  return h;
}
static struct __ftl_x_sym* __ftl_x_find(struct __ftl_x_mod* m, const char* name) {
  if (m->gnu) {
    unsigned int *g = m->gnu, h = __ftl_x_gnu_hash(name), nb = g[0], first = g[1], words = g[2];
    unsigned long* bloom = (unsigned long*)(g + 4);
    unsigned long w = bloom[h / 64 % words];
    if (!(w >> h % 64 & w >> (h >> g[3]) % 64 & 1)) return 0;
    unsigned int *buckets = (unsigned int*)(bloom + words), *chain = buckets + nb, i = buckets[h % nb];
    if (i < first) return 0;
    for (;; i++) {
      unsigned int c = chain[i - first];
      if ((c | 1) == (h | 1) && m->syms[i].section && !strcmp(m->strs + m->syms[i].name, name)) return &m->syms[i];
      if (c & 1) return 0;
    }
  }
  if (!m->hash) return 0;
  unsigned int nb = m->hash[0], *chain = m->hash + 2 + nb;
  for (unsigned int i = m->hash[2 + __ftl_x_sysv_hash(name) % nb]; i; i = chain[i])
    if (m->syms[i].section && m->syms[i].info >> 4 && !strcmp(m->strs + m->syms[i].name, name)) return &m->syms[i];
  return 0;
}
// How many symbols m has: only the hash tables say it. gcc's libraries mostly have just the GNU one; its last chain ends with the last symbol.
static unsigned int __ftl_x_symbols(struct __ftl_x_mod* m) {
  if (m->hash) return m->hash[1];
  if (!m->gnu) return 0;
  unsigned int *g = m->gnu, nb = g[0], first = g[1], last = 0;
  unsigned int *buckets = (unsigned int*)((unsigned long*)(g + 4) + g[2]), *chain = buckets + nb;
  for (unsigned int k = 0; k < nb; k++)
    if (buckets[k] > last) last = buckets[k];
  if (last < first) return first;
  while (!(chain[last - first] & 1)) last++;
  return last + 1;
}
// In m and the libraries it needs, nearest first.
static struct __ftl_x_sym* __ftl_x_find_in(
    struct __ftl_x_mod* m, const char* name, struct __ftl_x_mod** where, int walk) {
    if (m->seen == walk) return 0;
    m->seen = walk;
    struct __ftl_x_sym* s = __ftl_x_find(m, name);
    if (s) return *where = m, s;
    for (int k = 0; k < m->ndeps && !s; k++) s = __ftl_x_find_in(m->deps[k], name, where, walk);
    return s;
}
static struct __ftl_x_sym* __ftl_x_lookup(struct __ftl_x_mod* from, const char* name, struct __ftl_x_mod** where) {
  for (struct __ftl_x_mod* m = &__ftl_x_main; m; m = m->next)
    if (m->global) {
      struct __ftl_x_sym* s = __ftl_x_find(m, name);
      if (s) return *where = m, s;
    }
  return from ? __ftl_x_find_in(from, name, where, ++__ftl_x_walk) : 0;
}

static char* __ftl_x_tp(void) { return (char*)__builtin_thread_pointer(); }
// The program's own thread-locals, if it was linked from .o files.
static void (*__ftl_x_unit_init)(void);
static void (*__ftl_x_unit_fini)(void);
static __thread int __ftl_x_unit_seen;
void __ftl_x_units(void (*init)(void), void (*fini)(void)) { __ftl_x_unit_init = init, __ftl_x_unit_fini = fini; }
static void __ftl_x_tls_finis(void) {
  if (__ftl_x_unit_fini) __ftl_x_unit_fini();
  for (long id = __ftl_x_dtv_n - 1; id > 1; id--)
    if (__ftl_x_dtv[id] && __ftl_x_tls_mods[id]->tls_fini) __ftl_x_tls_mods[id]->tls_fini();
}
static void __ftl_x_dtv_free(void* v) {
  __ftl_x_tls_finis();
  for (long id = 2; id < __ftl_x_dtv_n; id++)
    if (__ftl_x_dtv[id]) free(((void**)__ftl_x_dtv[id])[-1]);
  free(__ftl_x_dtv);
  __ftl_x_dtv = 0;
  __ftl_x_dtv_n = 0;
}
// Makes a thread's objects at its first use of one. That can be in a destructor that an exception runs on its way: the
// compiler gives
// __ftl_x_tls_make a body that keeps the exception aside (Parser::exc_aside).
void __ftl_x_tls_run(void (*init)(void)) { init(); }
void __ftl_x_tls_make(void (*init)(void)) { __ftl_x_tls_run(init); }
__attribute__((noinline)) static char* __ftl_x_tls_block(long id) {
  if (id == 1) {
    if (!__ftl_x_unit_seen) {
      __ftl_x_unit_seen = 1;
      if (__ftl_x_unit_init && __ftl_gettid() != getpid()) {
        if (!__ftl_x_key_made) __ftl_x_key_made = pthread_key_create(&__ftl_x_key, __ftl_x_dtv_free) == 0;
        if (!__ftl_x_dtv) pthread_setspecific(__ftl_x_key, &__ftl_x_unit_seen);
        __ftl_x_tls_make(__ftl_x_unit_init);
      }
    }
    return __ftl_x_tp() - __ftl_x_self[2];
  }
  __ftl_x_enter();
  if (id >= __ftl_x_dtv_n) {
    long n = __ftl_x_ntls + 8;
    char** d = (char**)calloc((unsigned long)n, sizeof *d);
    if (!d) abort();
    if (__ftl_x_dtv) memcpy(d, __ftl_x_dtv, (unsigned long)__ftl_x_dtv_n * sizeof *d);
    free(__ftl_x_dtv);
    __ftl_x_dtv = d;
    __ftl_x_dtv_n = n;
    if (!__ftl_x_key_made) __ftl_x_key_made = pthread_key_create(&__ftl_x_key, __ftl_x_dtv_free) == 0;
    pthread_setspecific(__ftl_x_key, d);
  }
  if (!__ftl_x_dtv[id]) {
    struct __ftl_x_mod* m = __ftl_x_tls_mods[id];
    unsigned long align = m->tls_align < 16 ? 16 : m->tls_align;
    char* raw = (char*)calloc(1, m->tls_size + align + 16);
    if (!raw) abort();
    char* p = (char*)(((unsigned long)raw + 8 + align - 1) & -align);
    ((void**)p)[-1] = raw;
    memcpy(p, m->tls_image, m->tls_file);
    __ftl_x_dtv[id] = p;
    __ftl_x_leave();
    // (the main thread's objects are made by the library's constructors)
    if (m->tls_init && __ftl_gettid() != getpid()) __ftl_x_tls_make(m->tls_init);
    return p;
  }
  char* r = __ftl_x_dtv[id];
  __ftl_x_leave();
  return r;
}
void* __tls_get_addr(unsigned long* at) {
  long id = (long)at[0];
  if (id > 1 && id < __ftl_x_dtv_n && __ftl_x_dtv[id]) return __ftl_x_dtv[id] + at[1];
  if (id == 1 && __ftl_x_unit_seen) return __ftl_x_tp() - __ftl_x_self[2] + at[1];
  return __ftl_x_tls_block(id) + at[1];
}
#if defined(__aarch64__)
// gcc's code for thread-locals of a library: it calls the function at desc[0], which leaves all other registers as they
// are. The plugin writes that one (PluginParser::tls_descriptor); it calls __ftl_x_tls_distance with desc[1].
void __ftl_x_tls_descriptor(void) {}
long __ftl_x_tls_distance(unsigned long* at) { return (char*)__tls_get_addr(at) - __ftl_x_tp(); }
#endif

static void __ftl_x_parse(struct __ftl_x_mod* m) {
  long *pltsz = 0, *relasz = 0, *relrsz = 0;
  for (long* d = m->dyn; *d; d += 2) {
    char* p = m->base + d[1];
    switch (*d) {
      case 2: pltsz = d + 1; break;
      case 4: m->hash = (unsigned int*)p; break;
      case 5: m->strs = p; break;
      case 6: m->syms = (struct __ftl_x_sym*)p; break;
      case 7: m->rela = (struct __ftl_x_rela*)p; break;
      case 8: relasz = d + 1; break;
      case 12: m->init = (void (*)(void))p; break;
      case 13: m->fini = (void (*)(void))p; break;
      case 23: m->plt = (struct __ftl_x_rela*)p; break;
      case 25: m->inits = (void (**)(int, char**, char**))p; break;
      case 26: m->finis = (void (**)(void))p; break;
      case 27: m->ninits = d[1] / 8; break;
      case 28: m->nfinis = d[1] / 8; break;
      case 35: relrsz = d + 1; break;
      case 36: m->relr = (unsigned long*)p; break;
      case 0x6ffffef5: m->gnu = (unsigned int*)p; break;
    }
  }
  if (relasz) m->nrela = (unsigned long)*relasz / 24;
  if (pltsz) m->nplt = (unsigned long)*pltsz / 24;
  if (relrsz) m->nrelr = (unsigned long)*relrsz / 8;
  for (long* d = m->dyn; *d; d += 2) {
    if (*d == 14) m->name = m->strs + d[1];
    if (*d == 29 || (*d == 15 && !m->runpath)) m->runpath = m->strs + d[1];
  }
}

static struct __ftl_x_mod* __ftl_x_map(const char* path, int fd, unsigned long dev, unsigned long ino) {
  unsigned long head[512];
  long n = pread(fd, head, sizeof head, 0);
  unsigned char* h = (unsigned char*)head;
  if (n < 64 || head[0] != 0x00010102464c457fUL || *(unsigned int*)(h + 16) != __FTL_X_MACHINE)
    return __ftl_x_fail(path, ": not an " __FTL_X_MACHINE_NAME " shared library", 0), (struct __ftl_x_mod*)0;
  struct __ftl_x_ph* ph = (struct __ftl_x_ph*)(h + head[4]);
  int phn = *(unsigned short*)(h + 56);
  if (head[4] + (unsigned long)phn * 56 > (unsigned long)n)
    return __ftl_x_fail(path, ": unusual program headers", 0), (struct __ftl_x_mod*)0;
  unsigned long low = -1UL, high = 0, align = __FTL_X_PAGE;
  for (int k = 0; k < phn; k++)
    if (ph[k].type == 1) {
      if (ph[k].addr < low) low = ph[k].addr & -__FTL_X_PAGE;
      if (ph[k].addr + ph[k].mem > high) high = ph[k].addr + ph[k].mem;
      if (ph[k].align > align) align = ph[k].align;
    }
  if (low >= high) return __ftl_x_fail(path, ": nothing to load", 0), (struct __ftl_x_mod*)0;
  unsigned long size = (high - low + (__FTL_X_PAGE - 1)) & -__FTL_X_PAGE;
  char* at = (char*)mmap(0, size + align, 0, 0x4022, -1, 0);
  if (at == (char*)-1L) return __ftl_x_fail(path, ": out of address space", 0), (struct __ftl_x_mod*)0;
  char* base = (char*)(((unsigned long)at + align - 1) & -align);
  if (base > at) munmap(at, (unsigned long)(base - at));
  if (at + align > base) munmap(base + size, (unsigned long)(at + align - base));
  struct __ftl_x_mod* m = (struct __ftl_x_mod*)calloc(1, sizeof *m);
  m->low = base, m->high = base + size;
  m->base = base - low;
  m->path = strdup(path);
  const char* slash = strrchr(m->path, '/');
  m->name = slash ? slash + 1 : m->path;
  m->dev = dev, m->ino = ino;
  int ok = 1;
  for (int k = 0; k < phn; k++) {
    char* p = m->base + ph[k].addr;
    if (ph[k].type == 1) {
      int prot = (ph[k].flags & 4 ? 1 : 0) | (ph[k].flags & 2 ? 2 : 0) | (ph[k].flags & 1 ? 4 : 0);
      char* start = (char*)((unsigned long)p & -__FTL_X_PAGE);
      unsigned long skew = (unsigned long)(p - start);
      if (ph[k].file && mmap(start, ph[k].file + skew, prot, 0x12, fd, (long)(ph[k].off - skew)) == (void*)-1L) ok = 0;
      if (ok && ph[k].mem > ph[k].file) {
        char *end = p + ph[k].file, *page = (char*)(((unsigned long)end + (__FTL_X_PAGE - 1)) & -__FTL_X_PAGE),
             *stop = p + ph[k].mem;
        if (!ph[k].file) page = start;
        else if (prot & 2) memset(end, 0, (unsigned long)((page < stop ? page : stop) - end));
        if (stop > page && mmap(page, (unsigned long)(stop - page), prot, 0x32, -1, 0) == (void*)-1L) ok = 0;
      }
    } else if (ph[k].type == 2) {
      m->dyn = (long*)p;
    } else if (ph[k].type == 7 && ph[k].mem) {
      m->tls_image = p, m->tls_file = ph[k].file, m->tls_size = ph[k].mem, m->tls_align = ph[k].align;
    } else if (ph[k].type == 0x6474e552) {
      m->relro = (char*)((unsigned long)p & -__FTL_X_PAGE);
      m->relro_end = (char*)(((unsigned long)p + ph[k].mem) & -__FTL_X_PAGE);
    }
  }
  if (!ok || !m->dyn) {
    munmap(base, size);
    return __ftl_x_fail(path, ok ? ": no dynamic section" : ": cannot map it", 0), (struct __ftl_x_mod*)0;
  }
  __ftl_x_parse(m);
  if (m->tls_size) {
    long id = ++__ftl_x_ntls;
    if (id >= __ftl_x_tls_cap) {
      long cap = id * 2 + 8;
      struct __ftl_x_mod** t = (struct __ftl_x_mod**)calloc((unsigned long)cap, sizeof *t);
      if (__ftl_x_tls_mods) memcpy(t, __ftl_x_tls_mods, (unsigned long)__ftl_x_tls_cap * sizeof *t);
      __ftl_x_tls_mods = t;  // (the old table stays: another thread may be reading it)
      __ftl_x_tls_cap = cap;
    }
    m->tls_id = id;
    __ftl_x_tls_mods[id] = m;
    struct __ftl_x_sym* f = __ftl_x_find(m, "__ftl_x_tls_fini");
    if (f) m->tls_fini = (void (*)(void))(m->base + f->value);
    f = __ftl_x_find(m, "__ftl_x_tls_init");
    if (f) m->tls_init = (void (*)(void))(m->base + f->value);
  }
  __ftl_x_last->next = m;
  __ftl_x_last = m;
  return m;
}

// Tries dir/name for each directory of a ':' list, $ORIGIN being the directory of the module that asks.
static int __ftl_x_search(const char* dirs, const char* name, const char* origin, char* out, unsigned long cap) {
  while (dirs && *dirs) {
    unsigned long n = 0;
    const char* end = dirs;
    while (*end && *end != ':') end++;
    for (const char* p = dirs; p < end && n < cap - 1;) {
      unsigned long skip = !strncmp(p, "$ORIGIN", 7) ? 7 : !strncmp(p, "${ORIGIN}", 9) ? 9 : 0;
      if (!skip) { out[n++] = *p++; continue; }
      const char* slash = origin ? strrchr(origin, '/') : 0;
      if (!slash) out[n++] = '.';
      for (const char* o = origin; slash && o < (slash == origin ? slash + 1 : slash) && n < cap - 1;) out[n++] = *o++;
      p += skip;
    }
    if (!n) out[n++] = '.';
    if (n + strlen(name) + 2 < cap) {
      out[n++] = '/';
      strcpy(out + n, name);
      int fd = open(out, 0x80000);
      if (fd >= 0) return fd;
    }
    dirs = *end ? end + 1 : end;
  }
  return -1;
}
// The system's index of libraries, /etc/ld.so.cache (made by ldconfig): name -> path.
static int __ftl_x_cached(const char* name, char* out, unsigned long cap) {
  int fd = open("/etc/ld.so.cache", 0x80000), found = -1;
  if (fd < 0) return -1;
  struct stat st;
  unsigned long size = fstat(fd, &st) == 0 ? (unsigned long)st.st_size : 0;
  char* c = size > 48 ? (char*)mmap(0, size, 1, 2, fd, 0) : (char*)-1L;
  close(fd);
  if (c == (char*)-1L) return -1;
  unsigned long n = *(unsigned int*)(c + 20);
  if (!memcmp(c, "glibc-ld.so.cache1.1", 20) && n <= (size - 48) / 24)
    for (unsigned long k = 0; k < n && found < 0; k++) {
      // flags (the processor and the C library), name, path, unused, hardware capabilities (0: for every processor)
      unsigned int* e = (unsigned int*)(c + 48 + 24 * k);
      if (e[0] != __FTL_X_CACHE_FLAGS || e[4] || e[5] || e[1] >= size || e[2] >= size) continue;
      if (strnlen(c + e[1], size - e[1]) == size - e[1] || strcmp(c + e[1], name)) continue;
      unsigned long len = strnlen(c + e[2], size - e[2]);
      if (len == size - e[2] || len >= cap) continue;
      strcpy(out, c + e[2]);
      found = open(out, 0x80000);
    }
  munmap(c, size);
  return found;
}
static int __ftl_x_provided(const char* name) {
  static const char* const have[] = {"libc.so.6", "libm.so.6", "libpthread.so.0", "libdl.so.2", "librt.so.1",
                                     __FTL_X_LOADER, 0};
  for (int k = 0; have[k]; k++)
    if (!strcmp(have[k], name)) return 1;
  return 0;
}
static struct __ftl_x_mod* __ftl_x_load(const char* name, struct __ftl_x_mod* from) {
  char path[4096];
  int fd = -1;
  if (strchr(name, '/')) {
    if (strlen(name) < sizeof path) strcpy(path, name), fd = open(name, 0x80000);
  } else {
    for (struct __ftl_x_mod* m = __ftl_x_main.next; m; m = m->next)
      if (m->state && !strcmp(m->name, name)) return m;
    fd = __ftl_x_search(from->runpath, name, from->path, path, sizeof path);
    if (fd < 0) fd = __ftl_x_search(getenv("LD_LIBRARY_PATH"), name, 0, path, sizeof path);
    if (fd < 0 && from != &__ftl_x_main)
        fd = __ftl_x_search(__ftl_x_main.runpath, name, __ftl_x_main.path, path, sizeof path);
    if (fd < 0) fd = __ftl_x_cached(name, path, sizeof path);
    if (fd < 0) fd = __ftl_x_search("/lib64:/usr/lib64:/lib:/usr/lib", name, 0, path, sizeof path);
  }
  if (fd < 0) return __ftl_x_fail(name, ": cannot open shared library: ", strerror(errno)), (struct __ftl_x_mod*)0;
  struct stat st;
  if (fstat(fd, &st) == 0)
    for (struct __ftl_x_mod* m = __ftl_x_main.next; m; m = m->next)
      if (m->state && m->ino == st.st_ino && m->dev == st.st_dev) return close(fd), m;
  struct __ftl_x_mod* m = __ftl_x_map(path, fd, st.st_dev, st.st_ino);
  close(fd);
  if (!m) return 0;
  m->state = 1;
  return m;
}
static int __ftl_x_load_needed(struct __ftl_x_mod* m) {
  int n = 0;
  for (long* d = m->dyn; *d; d += 2) n += *d == 1;
  m->deps = (struct __ftl_x_mod**)calloc((unsigned long)n + 1, sizeof *m->deps);
  for (long* d = m->dyn; *d; d += 2)
    if (*d == 1 && !__ftl_x_provided(m->strs + d[1])) {
      struct __ftl_x_mod* l = __ftl_x_load(m->strs + d[1], m);
      if (!l) return 0;
      m->deps[m->ndeps++] = l;
    }
  return 1;
}

static int __ftl_x_relocate_table(struct __ftl_x_mod* m, struct __ftl_x_rela* r, unsigned long n, int late) {
  for (; n; n--, r++) {
    unsigned int type = (unsigned int)r->info, k = (unsigned int)(r->info >> 32);
    unsigned long* at = (unsigned long*)(m->base + r->at);
    if ((type == __ftl_x_r_choose) != late) continue;
    struct __ftl_x_mod* where = m;
    struct __ftl_x_sym* s = 0;
    char* value = 0;
    if (k) {
      s = &m->syms[k];
      const char* name = m->strs + s->name;
      if (s->info >> 4) {
        struct __ftl_x_sym* found = __ftl_x_lookup(m, name, &where);
        if (!found && s->info >> 4 != 2) return __ftl_x_fail(m->path, ": undefined symbol: ", name);
        s = found;
      }
      if (s) value = where->base + s->value;
      if (s && (s->info & 15) == 10) value = __FTL_X_CHOOSE(value);
    }
    switch (type) {
      case 0: break;
      case __ftl_x_r_abs: *at = (unsigned long)value + (unsigned long)r->add; break;
      case __ftl_x_r_glob: case __ftl_x_r_jump: *at = (unsigned long)value; break;
      case __ftl_x_r_relative: *at = (unsigned long)(m->base + r->add); break;
      case __ftl_x_r_module: *at = (unsigned long)(where == &__ftl_x_main ? 1 : where->tls_id); break;
      case __ftl_x_r_offset: *at = (s ? s->value : 0) + (unsigned long)r->add; break;
      case __ftl_x_r_choose: *at = (unsigned long)__FTL_X_CHOOSE(m->base + r->add); break;
#if defined(__aarch64__)
      case __ftl_x_r_descriptor: {
        unsigned long* place = (unsigned long*)malloc(2 * sizeof *place);
        if (!place) abort();
        place[0] = (unsigned long)(where == &__ftl_x_main ? 1 : where->tls_id);
        place[1] = (s ? s->value : 0) + (unsigned long)r->add;
        at[0] = (unsigned long)__ftl_x_tls_descriptor, at[1] = (unsigned long)place;
        break;
      }
#endif
      case __ftl_x_r_thread:
          if (where == &__ftl_x_main) {
              *at = (s ? s->value : 0) + (unsigned long)r->add - (unsigned long)__ftl_x_self[2];
              break;
          }
        return __ftl_x_fail(m->path, ": it uses the initial-exec TLS model, which this loader does not support", 0);
      default: return __ftl_x_fail(m->path, ": unsupported relocation", 0);
    }
  }
  return 1;
}
static int __ftl_x_relocate(struct __ftl_x_mod* m) {
  unsigned long* at = 0;
  for (unsigned long k = 0; k < m->nrelr; k++) {
    unsigned long w = m->relr[k];
    if (!(w & 1)) {
      at = (unsigned long*)(m->base + w);
      *at++ += (unsigned long)m->base;
      continue;
    }
    for (int b = 0; b < 63; b++)
      if (w >> (b + 1) & 1) at[b] += (unsigned long)m->base;
    at += 63;
  }
  for (int late = 0; late < 2; late++)
      if (!__ftl_x_relocate_table(m, m->rela, m->nrela, late) || !__ftl_x_relocate_table(m, m->plt, m->nplt, late))
          return 0;
  if (m->relro_end > m->relro) mprotect(m->relro, (unsigned long)(m->relro_end - m->relro), 1);
  return 1;
}

static void __ftl_x_run_finis(void) {
  // Newest first; a library's own atexit handlers have run already.
  for (struct __ftl_x_mod* last = 0;;) {
    struct __ftl_x_mod* m = __ftl_x_main.next;
    if (m == last || !m) return;
    while (m->next != last) m = m->next;
    last = m;
    if (m->state != 3) continue;
    m->state = 4;
    for (long k = m->nfinis; k-- > 0;) m->finis[k]();
    if (m->fini) m->fini();
  }
}
// The C++ library's variables (cout) are ready in every module before any constructor runs.
static void (*__ftl_x_std_main)(void);
void __ftl_x_std_first(void (*f)(void)) { __ftl_x_std_main = f; }
static void __ftl_x_std(void) {
  for (struct __ftl_x_mod* m = __ftl_x_main.next; m; m = m->next)
    if (m->state == 2) {
      struct __ftl_x_sym* f = __ftl_x_find(m, "__ftl_x_std_init");
      if (f) ((void (*)(void))(m->base + f->value))();
    }
}
static void __ftl_x_init(struct __ftl_x_mod* m) {
  if (m->state != 2) return;
  m->state = 3;
  for (int k = 0; k < m->ndeps; k++) __ftl_x_init(m->deps[k]);
  static int registered;
  if ((m->fini || m->nfinis) && !registered) registered = 1, atexit(__ftl_x_run_finis);
  if (m->init) m->init();
  for (long k = 0; k < m->ninits; k++) m->inits[k](__ftl_main_argc(), __ftl_main_argv(), __ftl_main_envp());
}
// Everything after 'last' has just been mapped: loads what it needs, relocates, runs the constructors.
static int __ftl_x_finish(struct __ftl_x_mod* last, int global) {
  for (struct __ftl_x_mod* m = last->next; m; m = m->next) {
    if (global) m->global = 1;
    if (!__ftl_x_load_needed(m)) return 0;
  }
  for (struct __ftl_x_mod* m = last->next; m; m = m->next) {
    if (!__ftl_x_relocate(m)) return 0;
    m->state = 2;
  }
  return 1;
}
static void __ftl_x_make_global(struct __ftl_x_mod* m) {
  if (m->global) return;
  m->global = 1;
  for (int k = 0; k < m->ndeps; k++) __ftl_x_make_global(m->deps[k]);
}
// At exit this thread's thread-local objects go first, then the program's objects and the handlers.
static void (*__ftl_x_statics)(void);
static void __ftl_x_exit(void) {
  __ftl_x_tls_finis();
  if (__ftl_x_statics) __ftl_x_statics();
}
static void __ftl_x_die(void) {
  const char* parts[4] = {__ftl_x_main.path, ": ", __ftl_x_err, "\n"};
  for (int k = 0; k < 4; k++)
    if (parts[k]) write(2, parts[k], strlen(parts[k]));
  _exit(127);
}

#if defined(__aarch64__)
// What gcc's functions put below their caller's stack and compare at their end.
unsigned long __stack_chk_guard;
#endif
void __ftl_x_start(void) {
  struct __ftl_x_mod* m = &__ftl_x_main;
#if defined(__aarch64__)
  __stack_chk_guard = *(unsigned long*)getauxval(25) & ~255UL;
#endif
  char exe[4096];
  long n = readlink("/proc/self/exe", exe, sizeof exe - 1);
  exe[n < 0 ? 0 : n] = 0;
  m->base = (char*)__ftl_x_self - __ftl_x_self[1];
  m->dyn = (long*)((char*)__ftl_x_self + __ftl_x_self[0]);
  m->path = strdup(exe);
  m->global = 1, m->state = 3, m->tls_id = 1;
  __ftl_x_last = m;
  __ftl_x_parse(m);
  __ftl_x_enter();
  if (!__ftl_x_load_needed(m) || !__ftl_x_finish(m, 1) || !__ftl_x_relocate(m)) __ftl_x_die();
  __ftl_x_statics = __ftl_statics_hook;
  __ftl_statics_hook = __ftl_x_exit;
  if (__ftl_x_std_main) __ftl_x_std_main();
  __ftl_x_std();
  for (int k = 0; k < m->ndeps; k++) __ftl_x_init(m->deps[k]);
  __ftl_x_leave();
}

void* __ftl_x_dlopen(const char* file, int mode) {
  if (!file) return &__ftl_x_main;
  __ftl_x_err = 0;
  __ftl_x_enter();
  struct __ftl_x_mod *last = __ftl_x_last, *m = 0;
  if (__ftl_x_provided(file)) {
    m = &__ftl_x_main;
  } else {
    int found = 0;
    m = __ftl_x_load(file, &__ftl_x_main);
    if (m) found = m->state > 1;
    if (m && !found && !__ftl_x_finish(last, (mode & 0x100) != 0)) m = 0;
    if (!m && last->next) {
      // Failed: forget what was mapped.
      for (struct __ftl_x_mod* f = last->next; f; f = f->next) {
        munmap(f->low, (unsigned long)(f->high - f->low));
        if (f->tls_id) __ftl_x_tls_mods[f->tls_id] = 0;
      }
      last->next = 0;
      __ftl_x_last = last;
    }
    if (m && mode & 0x100) __ftl_x_make_global(m);
    if (m) __ftl_x_std(), __ftl_x_init(m);
  }
  __ftl_x_leave();
  return m;
}
void* __ftl_x_dlsym(void* handle, const char* name) {
  __ftl_x_err = 0;
  __ftl_x_enter();
  struct __ftl_x_mod *where = 0, *m = (struct __ftl_x_mod*)handle;
  struct __ftl_x_sym* s = 0;
  if (!handle || m == &__ftl_x_main) {
    s = __ftl_x_lookup(0, name, &where);
  } else if (handle == (void*)-1L) {
    // RTLD_NEXT, taken as asked by the program: the first library that has it.
    for (m = __ftl_x_main.next; m && !s; m = m->next)
      if (m->global && (s = __ftl_x_find(m, name))) where = m;
  } else {
    s = __ftl_x_find_in(m, name, &where, ++__ftl_x_walk);
  }
  char* r = 0;
  if (!s) __ftl_x_fail("undefined symbol: ", name, 0);
  else if ((s->info & 15) == 6) r = __ftl_x_tls_block(where->tls_id) + s->value;
  else r = where->base + s->value;
  if (s && (s->info & 15) == 10) r = __FTL_X_CHOOSE(r);
  __ftl_x_leave();
  return r;
}
// Libraries stay loaded, as in musl.
int __ftl_x_dlclose(void* handle) { return 0; }
char* __ftl_x_dlerror(void) {
  char* e = __ftl_x_err;
  __ftl_x_err = 0;
  return e;
}
#if defined(__aarch64__)
int __ftl_x_dladdr(const void* addr, Dl_info* info);
void __ftl_x_other_long_double(void);
// Before a call of f, whose type shares a long double in memory (PluginParser::check_long_double).
void __ftl_x_same_long_double(void* f) {
  Dl_info i;
  if (__ftl_x_dladdr(f, &i)) __ftl_x_other_long_double();
}
#endif
int __ftl_x_dladdr(const void* addr, Dl_info* info) {
  const char* a = (const char*)addr;
  for (struct __ftl_x_mod* m = __ftl_x_main.next; m; m = m->next) {
    if (a < m->low || a >= m->high) continue;
    info->dli_fname = m->path;
    info->dli_fbase = m->low;
    info->dli_sname = 0;
    info->dli_saddr = 0;
    unsigned int n = __ftl_x_symbols(m);
    for (unsigned int k = 1; k < n; k++) {
      struct __ftl_x_sym* s = &m->syms[k];
      char* v = m->base + s->value;
      if (s->section && s->info >> 4 && (s->info & 15) != 6 && v <= a && v > (char*)info->dli_saddr &&
          (a < v + s->size || (a == v && !s->size)))
          info->dli_sname = m->strs + s->name, info->dli_saddr = v;
    }
    return 1;
  }
  return 0;
}
