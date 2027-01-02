// C++ across separately compiled files (plugins/interop/classes/tables.cpp describes the tables).
#define __FTL_X_NOWHERE (-9223372036854775807L - 1)
// g++'s coroutine frames: the function that resumes (none: done), the one that destroys, the promise.
// (The parameters' type says that they call: can_raise.)
void __ftl_x_coro_resume(void (**p)(void*)) { (*p)(p); }
void __ftl_x_coro_destroy(void (**p)(void*)) { p[1](p); }
int __ftl_x_coro_done(void* p) { return !*(void**)p; }
void* __ftl_x_coro_promise(void* p, long align, int from) {
  const long at = align > 16 ? align : 16;
  return from ? (char*)p - at : (char*)p + at;
}
// A type is a constant: hash of its name, the name, 1 for a pointer. No name: only its own file knows the type.
static int __ftl_x_same(const long* a, const long* b) {
  return a == b || (a[0] == b[0] && a[1] && b[1] && !strcmp((const char*)a[1], (const char*)b[1]));
}
// tab: the class table an object's word points to; cid: the place of that word in the static type; type: the class
// wanted, 0 for the whole object. Returns the distance, or NOWHERE. down: bases that are not public count too.
long __ftl_x_dcast(const long* tab, const long* type, long cid, int down) {
  if (!type) return cid - tab[-4];
  const long* b = tab + tab[-3];
  for (long n = *b++; n > 0; --n, b += 2)
      if (__ftl_x_same((const long*)b[0], type))
          return b[1] < 0 || (b[1] & 1 && !down) ? __FTL_X_NOWHERE : (b[1] >> 1) + cid - tab[-4];
  return __FTL_X_NOWHERE;
}
// A base class under construction, whose virtual base lies elsewhere than in an object of its own: a table with that
// place.
struct __ftl_x_placed {
  struct __ftl_x_placed* next;
  const long* from;
  long at;
  long tab[1];
};
static struct __ftl_x_placed* __ftl_x_placed_list;
static int __ftl_x_placed_mu;
const long* __ftl_x_place(const long* tab, long at) {
  if (tab[-4] == at) return tab;
  __ftl_mutex_lock(&__ftl_x_placed_mu);
  struct __ftl_x_placed* p = __ftl_x_placed_list;
  while (p && !(p->from == tab && p->at == at)) p = p->next;
  if (!p) {
    long n = tab[-3];
    n += 7 + 2 * tab[n];
    p = (struct __ftl_x_placed*)malloc(sizeof *p + 8 * (unsigned long)n);
    if (!p) __ftl_out_of_memory();
    memcpy(p->tab, tab - 6, 8 * (unsigned long)n);
    p->from = tab, p->at = at, p->tab[2] = at, p->next = __ftl_x_placed_list;
    __ftl_x_placed_list = p;
  }
  __ftl_mutex_unlock(&__ftl_x_placed_mu);
  return p->tab + 6;
}
// An exception's record stands in the word before the object: type, destructor, header size, flags (1: nullptr),
// type_info, name, count, then (type, code) of each type that catches it.
static const long* __ftl_x_record(void* obj) { return obj ? ((const long**)obj)[-1] : 0; }
long __ftl_x_isa(void* obj, const long* type) {
  const long* r = __ftl_x_record(obj);
  if (!r) return 0;
  if (__ftl_x_same((const long*)r[0], type) || (r[3] & 1 && type[2])) return 1;
  for (long i = 0; i < r[6]; ++i)
    if (__ftl_x_same((const long*)r[7 + 2 * i], type)) return r[8 + 2 * i];
  return 0;
}
void __ftl_x_exc_free(void* obj) {
  const long* r = __ftl_x_record(obj);
  if (r[1]) ((void (*)(void*))r[1])(obj);
  free((char*)obj - r[2]);
}
void* __ftl_x_exc_info(void* obj, int k) {
  const long* r = __ftl_x_record(obj);
  return r ? (void*)r[k] : 0;
}

// g++'s exceptions (plugins/interop/library_exceptions/throw.cpp). An object is known by the address behind the
// unwinder's header: for one that std::rethrow_exception made that is the end of a header without an object, which
// names the object thrown first. What stands in front of an object: libstdc++'s unwind-cxx.h, libc++abi's cxa_exception.h
// (there the count is a long, behind the word that names another object, and a header begins with these two).
#if defined(__APPLE__)
enum { __ftl_x_e_first = 120, __ftl_x_e_front = 16 };
#define __FTL_X_E_CLASS 0x434C4E47432B2B00  // "CLNGC++"
#else
enum { __ftl_x_e_first = 112, __ftl_x_e_front = 0 };
#define __FTL_X_E_CLASS 0x474E5543432B2B00  // "GNUCC++"
#endif
static void* __ftl_x_e_object(char* at) { return *(unsigned long*)(at - 32) & 1 ? *(void**)(at - __ftl_x_e_first) : at; }
void* __ftl_x_e_held(void* at) { return at ? __ftl_x_e_object((char*)at) : 0; }
int __ftl_x_e_class(void* header) {
    return *(unsigned long*)header >> 1 == __FTL_X_E_CLASS >> 1;
}  // with or without an object
void __ftl_x_e_thrown(void* obj, void* globals) {
#if defined(__APPLE__)
  *(long*)((char*)obj - 120) = 1;
#else
  *(int*)((char*)obj - 128) = 1;
#endif
  ++((unsigned*)globals)[2];
}
void* __ftl_x_e_again(void* globals) {
  char* e = *(char**)globals;
  if (!e) return 0;
  e += __ftl_x_e_front;
  *(int*)(e + 40) = -*(int*)(e + 40);
  ++((unsigned*)globals)[2];
  return e + 112;
}
// Whether the address lies in one of the frames that look at the flag: table: PluginParser::gnu_frame_table, entries of
// six words behind the first six.
int __ftl_x_e_ours(const long* table, long at) {
  for (const long* t = table + 6; *t; t += 6)
    if ((unsigned long)(at - t[1]) < (unsigned long)t[2] && t[4]) return 1;
  return 0;
}
// The object as a handler for the type sees it, as g++'s personality routine finds it.
static int __ftl_x_e_find(void* at, void* type, void** found) {
  void* obj = __ftl_x_e_object((char*)at);
  void* thrown = *(void**)((char*)obj - 112);
#if defined(__APPLE__)  // (can_catch, which reads a pointer itself)
  if (!(*(_Bool (***)(void*, void*, void**))type)[4](type, thrown, &obj)) return 0;
#else
  if ((*(_Bool (***)(void*))thrown)[2](thrown)) obj = *(void**)obj;
  if (!(*(_Bool (***)(void*, void*, void**, unsigned))type)[4](type, thrown, &obj, 1)) return 0;
#endif
  *found = obj;
  return 1;
}
int __ftl_x_e_isa(void* at, void* type) {
  void* found;
  return __ftl_x_e_find(at, type, &found);
}
void* __ftl_x_e_at(void* at, void* type) {
  void* found = 0;
  __ftl_x_e_find(at, type, &found);
  return found;
}
