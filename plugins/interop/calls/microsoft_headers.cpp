#pragma once
// Some of Microsoft's headers describe what is built into its compiler. In their place FTLC reads these (library.text).
// The functions that <intrin.h> declares are in rt/intrinsics_windows.c; other headers, as <winnt.h>, declare them too.

namespace Ftl {
namespace {
// <emmintrin.h> and the like: FTLC's functions. But _mm_prefetch is a function here, as <winnt.h> declares it, and its numbers
// are Microsoft's.
constexpr StringView vectors_h = R"(#pragma once
#include <x86intrin.h>
#undef _mm_prefetch
#undef _MM_HINT_NTA
#undef _MM_HINT_T0
#undef _MM_HINT_T1
#undef _MM_HINT_T2
#define _MM_HINT_NTA 0
#define _MM_HINT_T0 1
#define _MM_HINT_T1 2
#define _MM_HINT_T2 3
#ifdef __cplusplus
extern "C"
#endif
void _mm_prefetch(char const*, int);
)";
constexpr StringView intrin_h = R"(#pragma once
#include <vcruntime.h>
#include <setjmp.h>
#include <immintrin.h>
#undef __cpuid
#define _ReturnAddress() __builtin_return_address(0)
#ifdef __cplusplus
extern "C" {
#endif
#define __FTLX_EACH(type, n) \
  type _InterlockedExchange##n(type volatile*, type); type _InterlockedExchangeAdd##n(type volatile*, type); \
  type _InterlockedAnd##n(type volatile*, type); type _InterlockedOr##n(type volatile*, type); type _InterlockedXor##n(type volatile*, type); \
  type _InterlockedCompareExchange##n(type volatile*, type, type);
#define __FTLX_STEP(type, n) type _InterlockedIncrement##n(type volatile*); type _InterlockedDecrement##n(type volatile*);
__FTLX_EACH(char, 8) __FTLX_EACH(short, 16) __FTLX_EACH(long, ) __FTLX_EACH(long long, 64)
__FTLX_STEP(short, 16) __FTLX_STEP(long, ) __FTLX_STEP(long long, 64)
#undef __FTLX_EACH
#undef __FTLX_STEP
void* _InterlockedExchangePointer(void* volatile*, void*);
void* _InterlockedCompareExchangePointer(void* volatile*, void*, void*);
unsigned char _InterlockedCompareExchange128(long long volatile*, long long, long long, long long*);
unsigned char _interlockedbittestandset(long volatile*, long), _interlockedbittestandreset(long volatile*, long);
unsigned char _interlockedbittestandset64(long long volatile*, long long), _interlockedbittestandreset64(long long volatile*, long long);
unsigned char _BitScanForward(unsigned long*, unsigned long), _BitScanReverse(unsigned long*, unsigned long);
unsigned char _BitScanForward64(unsigned long*, unsigned long long), _BitScanReverse64(unsigned long*, unsigned long long);
unsigned char _bittest(long const*, long), _bittestandset(long*, long), _bittestandreset(long*, long), _bittestandcomplement(long*, long);
unsigned char _bittest64(long long const*, long long), _bittestandset64(long long*, long long), _bittestandreset64(long long*, long long);
unsigned char _bittestandcomplement64(long long*, long long);
unsigned char _rotl8(unsigned char, unsigned char), _rotr8(unsigned char, unsigned char);
unsigned short _rotl16(unsigned short, unsigned char), _rotr16(unsigned short, unsigned char);
unsigned int _rotl(unsigned int, int), _rotr(unsigned int, int);
unsigned long long _rotl64(unsigned long long, int), _rotr64(unsigned long long, int);
unsigned short _byteswap_ushort(unsigned short);
unsigned long _byteswap_ulong(unsigned long);
unsigned long long _byteswap_uint64(unsigned long long);
unsigned short __popcnt16(unsigned short), __lzcnt16(unsigned short);
unsigned int __popcnt(unsigned int), __lzcnt(unsigned int);
unsigned long long __popcnt64(unsigned long long), __lzcnt64(unsigned long long);
unsigned long long _umul128(unsigned long long, unsigned long long, unsigned long long*), __umulh(unsigned long long, unsigned long long);
long long _mul128(long long, long long, long long*), __mulh(long long, long long), __emul(int, int);
unsigned long long __emulu(unsigned int, unsigned int);
unsigned long long _udiv128(unsigned long long, unsigned long long, unsigned long long, unsigned long long*);
long long _div128(long long, long long, long long, long long*);
unsigned long long __shiftleft128(unsigned long long, unsigned long long, unsigned char), __shiftright128(unsigned long long, unsigned long long, unsigned char);
unsigned char __readgsbyte(unsigned long);
unsigned short __readgsword(unsigned long);
unsigned long __readgsdword(unsigned long);
unsigned long long __readgsqword(unsigned long);
void __writegsbyte(unsigned long, unsigned char), __writegsword(unsigned long, unsigned short), __writegsdword(unsigned long, unsigned long);
void __writegsqword(unsigned long, unsigned long long);
void __stosb(unsigned char*, unsigned char, unsigned long long), __stosw(unsigned short*, unsigned short, unsigned long long);
void __stosd(unsigned long*, unsigned long, unsigned long long), __stosq(unsigned long long*, unsigned long long, unsigned long long);
void __movsb(unsigned char*, unsigned char const*, unsigned long long), __movsw(unsigned short*, unsigned short const*, unsigned long long);
void __movsd(unsigned long*, unsigned long const*, unsigned long long), __movsq(unsigned long long*, unsigned long long const*, unsigned long long);
void __cpuid(int*, int), __cpuidex(int*, int, int);
void __debugbreak(void), __nop(void), __faststorefence(void), _ReadBarrier(void), _WriteBarrier(void), _ReadWriteBarrier(void);
__declspec(noreturn) void __fastfail(unsigned int);
__declspec(noreturn) void __ud2(void);
#ifdef __cplusplus
}
#endif
)";
// FTLC's va_list: <stdarg.h> builds on these. (Its own takes the address of the last parameter and goes on from there.)
constexpr StringView vadefs_h = R"(#pragma once
#define _INC_VADEFS
#include <sal.h>
#ifndef _UINTPTR_T_DEFINED
#define _UINTPTR_T_DEFINED
typedef unsigned __int64 uintptr_t;
#endif
#ifndef _VA_LIST_DEFINED
#define _VA_LIST_DEFINED
typedef __builtin_va_list va_list;
#endif
#define _ADDRESSOF(v) (&(v))
#define __crt_va_start(l, x) __builtin_va_start(l, x)
#define __crt_va_arg(l, t) __builtin_va_arg(l, t)
#define __crt_va_end(l) __builtin_va_end(l)
)";
StringView microsoft_text(const String& path) {
    const usize at = path.find_last_of("/\\") + 1;
    const StringView name = StringView(path).substr(at);
    if (!name.ends_with("intrin.h") && name != "vadefs.h") return {};
    // (only Microsoft's own: it stands beside <vcruntime.h>)
    if (!file_exists(path.substr(0, at) + "vcruntime.h")) return {};
    return name == "intrin.h" ? intrin_h : name == "vadefs.h" ? vadefs_h : vectors_h;
}
}
}
