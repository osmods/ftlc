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
//: --on=objects --hook=objects.write
//= 3
//: --on=objects -c --hook=objects.write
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
