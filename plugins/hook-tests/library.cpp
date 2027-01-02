// shared: the program is linked when it is loaded. objects: -c writes machine code.
//: --on=shared --hook=shared.declared:global --hook=shared.declared:where
//= shared.declared global false false
//= shared.declared everywhere true false
//= shared.declared elsewhere false true
//= shared.declared elsewhere false false
//= 3
//: --on=shared --hook=shared.address --hook=shared.live
//= shared.address
//= shared.live
//= 3
//: --on=shared --hook=shared.thread_local_call
//= shared.thread_local_call
//= 3
//: ONLY=linux --on=objects --hook=objects.write
//= 3
//: ONLY=linux --on=objects -c --hook=objects.write
//= objects.write out
extern "C" int printf(const char*, ...);
int global = 1;
inline int everywhere = 1;
thread_local int own = 1;
int main() {
    extern int elsewhere;
    printf("%d\n", global + everywhere + elsewhere * own);
}
int elsewhere = 1;
//: -O3 --on=shared --hook=shared.stays_call
//= shared.stays_call
extern int (*volatile next)(int);
[[gnu::noinline]] int last(int n) { return n - next(n); }
[[gnu::noinline]] int first(int n) { return last(n + 1); }
int same(int n) { return n; }
int (*volatile next)(int) = same;
int main() { return first(1); }
//: --on=shared --hook=shared.elsewhere
//= shared.elsewhere mine::atoi atoi
namespace mine {
extern "C" int atoi(const char*);
}
int main() { return mine::atoi("0"); }
// (on macOS a plugin has to give thread-locals their descriptors, so the program needs more than this one)
//: ONLY=macos --on=shared --stop=shared.thread_object
//= shared.thread_object
//: ONLY=linux --on=shared --hook=shared.thread_object
//= shared.thread_object
//= 1
//= gone
extern "C" int printf(const char*, ...);
struct Last {
    int n = 1;
    ~Last() { printf("gone\n"); }
};
int main() {
    thread_local Last last;
    printf("%d\n", last.n);
}
//: ONLY=windows --on=shared --stop=shared.fill_pe
//= shared.fill_pe
//: ONLY=macos --on=shared --hook=shared.plan --hook=shared.section --hook=shared.fill
//= shared.plan
//= shared.section
//= shared.fill
//= 7 stands in __mine
extern "C" int printf(const char*, ...);
int mine = 7;
struct Section {
    char name[16], segment[16];
    unsigned long at, size;
    unsigned rest[8];
};
int main() {
    auto* p = (const unsigned char*)((unsigned long)&mine & ~0xffful);
    while (*(const unsigned*)p != 0xfeedfacf) p -= 0x1000;  // (this program's header)
    for (const unsigned* c = (const unsigned*)p + 8; c[0] != 0x1d; c += c[1] / 4)
        for (unsigned k = 0; c[0] == 0x19 && k < c[16]; ++k) {
            const Section& s = ((const Section*)(c + 18))[k];
            if (__builtin_strcmp(s.name, "__mine")) continue;
            printf("%d stands in %s\n", *(const int*)(p + (s.at - 0x100000000)), s.name);
            return (const int*)(p + (s.at - 0x100000000)) != &mine;
        }
    return 2;
}
