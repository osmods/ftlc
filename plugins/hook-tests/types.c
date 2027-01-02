// c_types: the sizes of C's types, bit-fields and enumerations as in Microsoft's C
//: --on=c_types
//= long 4 4 int long unsigned long
//= wchar_t 2 6
//= bit-fields 8 4 8
//= enum int
//: -O3 --on=c_types
//= long 4 4 int long unsigned long
//= wchar_t 2 6
//= bit-fields 8 4 8
//= enum int
//: -O3
//= long 8 8 int long long
//= wchar_t 4 12
//= bit-fields 4 4 8
//= enum unsigned
int printf(const char*, ...);
#define NAME(x) _Generic(x, int: "int", unsigned: "unsigned", long: "long", unsigned long: "unsigned long", default: "other")
struct Mixed { char a : 3; int b : 5; };   // (types of two sizes don't share one)
struct Same { int a : 3; unsigned b : 5; };
struct Zero { char a : 1; int b; };
enum E { one = 1 };
long minus = -2;
int main(void) {
  enum E e = one;
  printf("long %d %d %s %s %s\n", (int)sizeof(long), (int)sizeof minus, NAME(2147483647), NAME(minus + 1), NAME(minus + 4000000000u));
  printf("wchar_t %d %d\n", (int)sizeof L'a', (int)sizeof L"ab");
  printf("bit-fields %d %d %d\n", (int)sizeof(struct Mixed), (int)sizeof(struct Same), (int)sizeof(struct Zero));
  printf("enum %s\n", NAME(e));
}
