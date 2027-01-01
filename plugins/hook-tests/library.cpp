// dynamic_image: the program is linked when it is loaded. objects: -c writes machine code.
//: --on=dynamic_image --hook=declared:global --hook=declared:where
//= declared global false false
//= declared everywhere true false
//= declared elsewhere false true
//= declared elsewhere false false
//= 3
//: --on=dynamic_image --hook=global_addr --hook=live
//= global_addr
//= live
//= 3
//: --on=dynamic_image --hook=thread_local_call
//= thread_local_call
//= 3
//: --on=objects -c --stop=object
//= object out
extern "C" int printf(const char*, ...);
int global = 1;
inline int everywhere = 1;
thread_local int own = 1;
int main() {
    extern int elsewhere;
    printf("%d\n", global + everywhere + elsewhere * own);
}
int elsewhere = 1;
//: -O3 --on=dynamic_image --hook=stays_call
//= stays_call
extern int (*volatile next)(int);
[[gnu::noinline]] int last(int n) { return n - next(n); }
[[gnu::noinline]] int first(int n) { return last(n + 1); }
int same(int n) { return n; }
int (*volatile next)(int) = same;
int main() { return first(1); }
//: --on=dynamic_image --hook=elsewhere
//= elsewhere mine::atoi atoi
namespace mine {
extern "C" int atoi(const char*);
}
int main() { return mine::atoi("0"); }
