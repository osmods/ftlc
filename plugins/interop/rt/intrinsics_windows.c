#if defined(__ftl_windows__)
// Functions that are built into Microsoft's compiler, for .obj files whose source has Microsoft's headers: they declare them,
// and no library of Microsoft's has them. (long has 8 bytes here and 4 there: int stands for it.)
#define __FTL_X_EACH(type, n) \
  type __ftl_x_s__InterlockedExchange##n(type volatile* p, type v) { return __atomic_exchange_n(p, v, 5); } \
  type __ftl_x_s__InterlockedExchangeAdd##n(type volatile* p, type v) { return __atomic_fetch_add(p, v, 5); } \
  type __ftl_x_s__InterlockedAnd##n(type volatile* p, type v) { return __atomic_fetch_and(p, v, 5); } \
  type __ftl_x_s__InterlockedOr##n(type volatile* p, type v) { return __atomic_fetch_or(p, v, 5); } \
  type __ftl_x_s__InterlockedXor##n(type volatile* p, type v) { return __atomic_fetch_xor(p, v, 5); } \
  type __ftl_x_s__InterlockedCompareExchange##n(type volatile* p, type v, type was) { return __atomic_compare_exchange_n(p, &was, v, 0, 5, 5), was; }
#define __FTL_X_STEP(type, n) \
  type __ftl_x_s__InterlockedIncrement##n(type volatile* p) { return __atomic_add_fetch(p, 1, 5); } \
  type __ftl_x_s__InterlockedDecrement##n(type volatile* p) { return __atomic_sub_fetch(p, 1, 5); }
__FTL_X_EACH(char, 8)
__FTL_X_EACH(short, 16)
__FTL_X_EACH(int, )
__FTL_X_EACH(long, 64)
__FTL_X_STEP(short, 16)
__FTL_X_STEP(int, )
__FTL_X_STEP(long, 64)
void* __ftl_x_s__InterlockedExchangePointer(void* volatile* p, void* v) { return (void*)__atomic_exchange_n((long volatile*)p, (long)v, 5); }
void* __ftl_x_s__InterlockedCompareExchangePointer(void* volatile* p, void* v, void* was) { return (void*)__ftl_x_s__InterlockedCompareExchange64((long volatile*)p, (long)v, (long)was); }
unsigned char __ftl_x_s__InterlockedCompareExchange128(long volatile* p, long high, long low, long* was) {
  unsigned char same;
  __asm__ volatile("lock cmpxchg16b %1\n\tsete %0" : "=q"(same), "+m"(*p), "+a"(was[0]), "+d"(was[1]) : "b"(low), "c"(high) : "cc", "memory");
  return same;
}
unsigned char __ftl_x_s__interlockedbittestandset(int volatile* p, int n) { return __atomic_fetch_or(p + (n >> 5), 1 << (n & 31), 5) >> (n & 31) & 1; }
unsigned char __ftl_x_s__interlockedbittestandreset(int volatile* p, int n) { return __atomic_fetch_and(p + (n >> 5), ~(1 << (n & 31)), 5) >> (n & 31) & 1; }
unsigned char __ftl_x_s__interlockedbittestandset64(long volatile* p, long n) { return __atomic_fetch_or(p + (n >> 6), 1L << (n & 63), 5) >> (n & 63) & 1; }
unsigned char __ftl_x_s__interlockedbittestandreset64(long volatile* p, long n) { return __atomic_fetch_and(p + (n >> 6), ~(1L << (n & 63)), 5) >> (n & 63) & 1; }
unsigned char __ftl_x_s__BitScanForward(unsigned* at, unsigned v) { return v ? *at = (unsigned)__builtin_ctz(v), 1 : 0; }
unsigned char __ftl_x_s__BitScanReverse(unsigned* at, unsigned v) { return v ? *at = 31 - (unsigned)__builtin_clz(v), 1 : 0; }
unsigned char __ftl_x_s__BitScanForward64(unsigned* at, unsigned long v) { return v ? *at = (unsigned)__builtin_ctzl(v), 1 : 0; }
unsigned char __ftl_x_s__BitScanReverse64(unsigned* at, unsigned long v) { return v ? *at = 63 - (unsigned)__builtin_clzl(v), 1 : 0; }
#define __FTL_X_BITS(type, one, shift, n) \
  unsigned char __ftl_x_s__bittest##n(const type* p, type k) { return p[k >> shift] >> (k & (one << shift) - 1) & 1; } \
  unsigned char __ftl_x_s__bittestandset##n(type* p, type k) { unsigned char r = __ftl_x_s__bittest##n(p, k); return p[k >> shift] |= one << (k & (one << shift) - 1), r; } \
  unsigned char __ftl_x_s__bittestandreset##n(type* p, type k) { unsigned char r = __ftl_x_s__bittest##n(p, k); return p[k >> shift] &= ~(one << (k & (one << shift) - 1)), r; } \
  unsigned char __ftl_x_s__bittestandcomplement##n(type* p, type k) { unsigned char r = __ftl_x_s__bittest##n(p, k); return p[k >> shift] ^= one << (k & (one << shift) - 1), r; }
__FTL_X_BITS(int, 1, 5, )
__FTL_X_BITS(long, 1L, 6, 64)
unsigned char __ftl_x_s__rotl8(unsigned char v, unsigned char n) { return (unsigned char)(v << (n & 7) | v >> (-n & 7)); }
unsigned char __ftl_x_s__rotr8(unsigned char v, unsigned char n) { return (unsigned char)(v >> (n & 7) | v << (-n & 7)); }
unsigned short __ftl_x_s__rotl16(unsigned short v, unsigned char n) { return (unsigned short)(v << (n & 15) | v >> (-n & 15)); }
unsigned short __ftl_x_s__rotr16(unsigned short v, unsigned char n) { return (unsigned short)(v >> (n & 15) | v << (-n & 15)); }
unsigned short __ftl_x_s___popcnt16(unsigned short v) { return (unsigned short)__builtin_popcount(v); }
unsigned __ftl_x_s___popcnt(unsigned v) { return (unsigned)__builtin_popcount(v); }
unsigned long __ftl_x_s___popcnt64(unsigned long v) { return (unsigned long)__builtin_popcountl(v); }
unsigned short __ftl_x_s___lzcnt16(unsigned short v) { return v ? (unsigned short)(__builtin_clz(v) - 16) : 16; }
unsigned __ftl_x_s___lzcnt(unsigned v) { return v ? (unsigned)__builtin_clz(v) : 32; }
unsigned long __ftl_x_s___lzcnt64(unsigned long v) { return v ? (unsigned long)__builtin_clzl(v) : 64; }
unsigned long __ftl_x_s__umul128(unsigned long a, unsigned long b, unsigned long* high) {
  unsigned __int128 r = (unsigned __int128)a * b;
  return *high = (unsigned long)(r >> 64), (unsigned long)r;
}
long __ftl_x_s__mul128(long a, long b, long* high) {
  __int128 r = (__int128)a * b;
  return *high = (long)(r >> 64), (long)r;
}
unsigned long __ftl_x_s___umulh(unsigned long a, unsigned long b) { return (unsigned long)((unsigned __int128)a * b >> 64); }
long __ftl_x_s___mulh(long a, long b) { return (long)((__int128)a * b >> 64); }
long __ftl_x_s___emul(int a, int b) { return (long)a * b; }
unsigned long __ftl_x_s___emulu(unsigned a, unsigned b) { return (unsigned long)a * b; }
unsigned long __ftl_x_s__udiv128(unsigned long high, unsigned long low, unsigned long by, unsigned long* rest) {
  unsigned long q;
  __asm__("divq %4" : "=a"(q), "=d"(*rest) : "0"(low), "1"(high), "rm"(by) : "cc");
  return q;
}
long __ftl_x_s__div128(long high, long low, long by, long* rest) {
  long q;
  __asm__("idivq %4" : "=a"(q), "=d"(*rest) : "0"(low), "1"(high), "rm"(by) : "cc");
  return q;
}
unsigned long __ftl_x_s___shiftleft128(unsigned long low, unsigned long high, unsigned char n) { return n & 63 ? high << (n & 63) | low >> (64 - (n & 63)) : high; }
unsigned long __ftl_x_s___shiftright128(unsigned long low, unsigned long high, unsigned char n) { return n & 63 ? low >> (n & 63) | high << (64 - (n & 63)) : low; }
#define __FTL_X_GS(type, name, move, reg) \
  type __ftl_x_s___readgs##name(unsigned at) { \
    type v; \
    __asm__ volatile(move " %%gs:(%1), %0" : "=" reg(v) : "r"((unsigned long)at)); \
    return v; \
  } \
  void __ftl_x_s___writegs##name(unsigned at, type v) { __asm__ volatile(move " %0, %%gs:(%1)" : : reg(v), "r"((unsigned long)at) : "memory"); }
__FTL_X_GS(unsigned char, byte, "movb", "q")
__FTL_X_GS(unsigned short, word, "movw", "r")
__FTL_X_GS(unsigned, dword, "movl", "r")
__FTL_X_GS(unsigned long, qword, "movq", "r")
#define __FTL_X_REP(type, n) \
  void __ftl_x_s___stos##n(type* to, type v, unsigned long count) { __asm__ volatile("rep stos" #n : "+D"(to), "+c"(count) : "a"(v) : "memory"); } \
  void __ftl_x_s___movs##n(type* to, const type* from, unsigned long count) { __asm__ volatile("rep movs" #n : "+D"(to), "+S"(from), "+c"(count) : : "memory"); }
__FTL_X_REP(unsigned char, b)
__FTL_X_REP(unsigned short, w)
__FTL_X_REP(unsigned long, q)
void __ftl_x_s___stosd(unsigned* to, unsigned v, unsigned long count) { __asm__ volatile("rep stosl" : "+D"(to), "+c"(count) : "a"(v) : "memory"); }
void __ftl_x_s___movsd(unsigned* to, const unsigned* from, unsigned long count) { __asm__ volatile("rep movsl" : "+D"(to), "+S"(from), "+c"(count) : : "memory"); }
void __ftl_x_s___cpuidex(int* r, int leaf, int sub) { __asm__ volatile("cpuid" : "=a"(r[0]), "=b"(r[1]), "=c"(r[2]), "=d"(r[3]) : "0"(leaf), "2"(sub)); }
void __ftl_x_s___cpuid(int* r, int leaf) { __ftl_x_s___cpuidex(r, leaf, 0); }
void __ftl_x_s__mm_prefetch(const char* p, int how) { __builtin_prefetch(p, 0, 3); }
void __ftl_x_s___debugbreak(void) { __asm__ volatile("int3"); }
void __ftl_x_s___nop(void) { __asm__ volatile("nop"); }
void __ftl_x_s___ud2(void) { __builtin_trap(); }
void __ftl_x_s___fastfail(unsigned code) {
  __asm__ volatile("int $0x29" : : "c"(code));
  __builtin_unreachable();
}
void __ftl_x_s___faststorefence(void) { __atomic_thread_fence(5); }
void __ftl_x_s__ReadBarrier(void) { __atomic_signal_fence(5); }
void __ftl_x_s__WriteBarrier(void) { __atomic_signal_fence(5); }
void __ftl_x_s__ReadWriteBarrier(void) { __atomic_signal_fence(5); }
#endif
