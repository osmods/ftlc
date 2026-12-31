// ftlc-ext: which function-local static each registered exit handler destroys (ftlx/dyn/dynamic.cpp, ftlx_statics).
long* __ftl_x_static_list;
static int __ftl_x_statics_n;
static int __ftl_x_statics_cap;
static int __ftl_x_statics_mu;
// g: the static's guard, which holds its number.
void __ftl_x_push_static(long* g) {
  __ftl_mutex_lock(&__ftl_x_statics_mu);
  if (__ftl_x_statics_n == __ftl_x_statics_cap) {
    int cap = __ftl_x_statics_cap ? 2 * __ftl_x_statics_cap : 32;
    long* p = (long*)realloc(__ftl_x_static_list, (unsigned long)cap * sizeof *p);
    if (!p) __ftl_out_of_memory();
    __ftl_x_static_list = p, __ftl_x_statics_cap = cap;
  }
  __ftl_x_static_list[__ftl_x_statics_n++] = *g;
  __ftl_mutex_unlock(&__ftl_x_statics_mu);
}
long __ftl_x_pop_static(void) {
  __ftl_mutex_lock(&__ftl_x_statics_mu);
  long k = __ftl_x_statics_n ? __ftl_x_static_list[--__ftl_x_statics_n] : 0;
  __ftl_mutex_unlock(&__ftl_x_statics_mu);
  return k;
}
