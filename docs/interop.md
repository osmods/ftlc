# Working with other compilers' code

The plugin `plugins/interop` lets programs built with FTLC work together with code from gcc, g++, clang and, in C, Microsoft's compiler. It is
for Linux on x86-64 and ARM64, for macOS on ARM64, for iOS, and for Windows on x86-64. The page describes Linux; what differs
[on ARM64](#arm64), [on macOS](#macos), [for iOS](#ios) and [on Windows](#windows) is at the end.
FTLC's own way to open a library while a program runs, `-fdlopen`, is described in [shared libraries](shared-libraries.md). It can't be
combined with the options here; the compiler says so.

Build a compiler with it ([plugins](plugins.md) has more on that):

```sh
echo '#include "interop/interop.cpp"' > plugins/ftlc_plugins.inc
sh plugins/build.sh
```

The examples below call it `ftlc-plugins`. Without the options on this page it compiles as `ftlc` does.

| Option | What it does |
|---|---|
| `-freal-function-pointers` | Function pointers are code addresses |
| `-shared` | Writes a shared library |
| `libX.so`, `-lX` | Links with a shared library |
| `-rdynamic` | Offers the program's functions to libraries it opens with `dlopen` |
| `-fvisibility=hidden`, `-Wl,-soname,NAME`, `-Wl,-rpath,DIR` | As with gcc |
| `--libc=system` | Uses the system's C library (glibc) |
| `--own=NAMES` | With `--libc=system`: these functions stay FTLC's |
| `-nostdlib` | No C library and no startup code |
| `-ffreestanding` | `__STDC_HOSTED__` is 0 |
| `-fclass-tables` | C++ classes and exceptions that other files of FTLC's can use; on by itself where needed |
| `-fabi=gnu` | C++ classes and names as g++ and clang have them |
| `-stdlib=libstdc++` | The C++ library of the installed g++ |
| `X.o`, `libX.a` | Links files made by other compilers |
| `-c -fobject-code` | Writes `.o` files with machine code |

## Function pointers

In FTLC a function pointer is normally a number that only FTLC's own code understands. With `-freal-function-pointers` it is the address of
the function's code, so any code can call it, also from inside a struct or a table.

```c
// twice.c
#include <stdio.h>
int twice(int x) { return 2 * x; }
int main(void) {
    int (*f)(int) = twice;
    printf("%s, %d\n", (unsigned long)f > 4096 ? "an address" : "a number", f(21));
}
```

```sh
ftlc-plugins -freal-function-pointers twice.c -o twice && ./twice     # an address, 42
```

- A `va_list` can't be passed between FTLC's code and other compilers' code, except to the C library's own functions. Functions that take
  `...` work in both directions.
- The option is on by itself in shared libraries and in programs that link with one.

## Shared libraries

`-shared` writes a library, `-lX` or the file's name links with one. A program brings its own loader, so it doesn't need glibc.

```c
// greet.c
#include <stdio.h>
void greet(const char* (*name)(void)) { printf("hello %s\n", name()); }
```

```c
// greeting.c
void greet(const char* (*name)(void));
const char* world(void) { return "world"; }
int main(void) { greet(world); }
```

```sh
ftlc-plugins -shared greet.c -o libgreet.so
ftlc-plugins greeting.c -L. -lgreet -Wl,-rpath,. -o greeting && ./greeting     # hello world
```

- To open libraries only with `dlopen`, build the program with `-freal-function-pointers -rdynamic`.
- A library has no C library of its own; it uses the program's, so both share one `malloc` and one `stdout`. Both must come from the same
  version of FTLC, unless the library uses no function of the C library.
- `dlclose` unloads nothing. `#pragma GCC visibility` has no effect; the attribute does, except on
  members of classes.
- A library can replace most functions of the C library for the program, but not `malloc` and its family.

## The C library

With `--libc=system` the code uses glibc instead of FTLC's C library: its headers in `/usr/include` and its functions. A library built that
way can be used by programs of gcc:

```c
// sum.c
#include <stdio.h>
void print_sum(int n, const int* v) {
    int s = 0;
    for (int i = 0; i < n; i++) s += v[i];
    printf("sum %d\n", s);
}
```

```c
// use_sum.c
void print_sum(int n, const int* v);
int main(void) { print_sum(3, (int[]){1, 2, 3}); }
```

```sh
ftlc-plugins --libc=system -shared sum.c -o libsum.so
gcc use_sum.c ./libsum.so -o use_sum && ./use_sum     # sum 6
```

Which one for a shared library?

- Used by programs of other compilers: `--libc=system`.
- Used only by FTLC's programs: the default, which uses the C library inside the program.
- It only computes: `-nostdlib` works everywhere.

What `--libc=system` means:

- All functions of the C library are glibc's. Only what gcc builds in as well, such as `strlen` and `memcpy`, is still compiled into the
  program.
- All C and C++ files of a program need the option, also when they are compiled with `-c`. Files with different C libraries are refused.
- The headers have to be installed: the package is called `libc6-dev` or `glibc-devel`.
- FTLC's C++ library stays FTLC's, on top of glibc, with its own `std::jmp_buf` and `std::fpos_t`.
- `-D_FORTIFY_SOURCE=N` has no effect: glibc's checks are written for gcc.

Keeping some of FTLC's functions with `--libc=system`:

- `--own=printf,strtod` keeps these two. Their text is written through glibc, so the order of the output stays right. The locale's decimal
  point isn't used.
- `--own=memory` keeps `malloc` and its family, for the whole program. Not with `-shared`. A thread started by other code that only frees
  memory keeps up to 0.5 MB per block size when it ends.
- Functions that share data with others (files, threads, locale) are refused with a message.

Limits: `-nostdlib` can't be combined with libraries on the command line or with `-pie`. With `--libc=system`, `std::cin` may hold one
character that `scanf` or `getchar` then miss.

## C++ across files

Classes with virtual functions, `dynamic_cast`, exceptions, `std::function`, static variables of templates and `thread_local` variables
work between a program and its libraries as if they had been compiled together. This needs `-fclass-tables`, which is on by itself with
`-shared`, `-rdynamic` and C++ libraries; `-fno-class-tables` turns it off.

```cpp
// shape.h
struct Shape { virtual double area() const = 0; virtual ~Shape() {} };
struct Bad { int code; };
Shape* square(double side);   // throws Bad
```

```cpp
// shape.cpp
#include "shape.h"
struct Square : Shape { double s; Square(double s) : s(s) {} double area() const override { return s * s; } };
Shape* square(double side) { if (side < 0) throw Bad{7}; return new Square(side); }
```

```cpp
// area.cpp
#include <cstdio>
#include "shape.h"
int main() {
    Shape* s = square(3);
    std::printf("%g\n", s->area());
    delete s;
    try { square(-1); } catch (const Bad& b) { std::printf("Bad %d\n", b.code); }
}
```

```sh
ftlc-plugins -shared shape.cpp -o libshape.so
ftlc-plugins area.cpp ./libshape.so -o area && ./area     # 9, then Bad 7
```

- All files must come from the same version of FTLC.

## C++ of g++ and clang

With `-fabi=gnu` the plugin follows the Itanium C++ ABI, as g++ and clang do: class layout, virtual tables, type information, pointers to members
and the names of functions. Either side can call the other's functions, derive from its classes and override its virtual functions.

```cpp
// animal.h
struct Animal { virtual const char* says() const; virtual ~Animal(); int legs = 4; };
void hear(const Animal& a);
```

```cpp
// animal.cpp
#include <cstdio>
#include "animal.h"
const char* Animal::says() const { return "..."; }
Animal::~Animal() {}
void hear(const Animal& a) { std::printf("%s from %d legs\n", a.says(), a.legs); }
```

```cpp
// duck.cpp
#include "animal.h"
struct Duck : Animal { Duck() { legs = 2; } const char* says() const override { return "quack"; } };
int main() { hear(Duck()); }
```

```sh
g++ -shared -fPIC animal.cpp -o libanimal.so
ftlc-plugins -fabi=gnu --libc=system duck.cpp ./libanimal.so -o duck && ./duck     # quack from 2 legs
```

- All C++ files of a program need the same `-fabi`. `-fabi=ftlc` is the default.
- Types of the C++ library and exceptions cross only with `-stdlib=libstdc++`, the next section.

## g++'s C++ library

With `-stdlib=libstdc++` the plugin uses the headers and the library of the installed g++ instead of FTLC's. Strings, containers, smart pointers,
streams and coroutines can then be passed to and from g++'s code, and an exception thrown on one side can be caught on the other. It turns
on `-fabi=gnu` and `--libc=system`. `-stdlib=ftlc` is the default.

```cpp
// words.cpp
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
std::vector<std::string> words(const std::string& text) {
    if (text.empty()) throw std::invalid_argument("no text");
    std::istringstream in(text);
    std::vector<std::string> out;
    for (std::string w; in >> w;) out.push_back(w);
    return out;
}
```

```cpp
// count.cpp
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
std::vector<std::string> words(const std::string& text);
int main() {
    std::cout << words("made by g++").size() << " words\n";
    try { words(""); } catch (const std::exception& e) { std::cout << "caught: " << e.what() << "\n"; }
}
```

```sh
g++ -shared -fPIC words.cpp -o libwords.so
ftlc-plugins -stdlib=libstdc++ count.cpp ./libwords.so -o count && ./count     # 3 words, then caught: no text
```

- Exceptions of types aligned to more than 16 bytes aren't supported. `pthread_cancel` and `pthread_exit` run no destructors of FTLC's functions.
- A virtual call takes about twice as long as in g++'s own code, as an exception may come out of it from either side.
- `std::uncaught_exceptions()` is 1 while a suspended coroutine is destroyed.

## .o and .a files of other compilers

Files of gcc, g++ and clang can be given on the command line beside FTLC's sources. C++ files need `-fabi=gnu` or `-stdlib=libstdc++`, as
above.

```c
// hypot3.c
#include <math.h>
double hypot3(double a, double b, double c) { return sqrt(a * a + b * b + c * c); }
```

```c
// length.c
#include <stdio.h>
double hypot3(double, double, double);
int main(void) { printf("%g\n", hypot3(2, 3, 6)); }
```

```sh
gcc -O2 -c hypot3.c -o hypot3.o
ftlc-plugins length.c hypot3.o -o length && ./length     # 7
```

- Files compiled with `-flto` and 32-bit files are refused. For `-pie`, the files must be compiled for it too.

## .o files with machine code

FTLC's `-c` normally stores the source and compiles everything at the link. With `-fobject-code` the `.o` file has machine code, in the
standard ELF format: after an edit, only that file is compiled again, and the link joins the results.

```cpp
// a.cpp
#include <cstdio>
int answer();
int main() { std::printf("%d\n", answer()); }
```

```cpp
// b.cpp
int answer() { return 42; }
```

```sh
ftlc-plugins -O2 -c -fobject-code a.cpp -o a.o
ftlc-plugins -O2 -c -fobject-code b.cpp -o b.o
ftlc-plugins a.o b.o -o answer && ./answer     # 42
```

With `--libc=system` other compilers can link the files too. For C++ that needs `-stdlib=libstdc++`, and g++ for the link:

```sh
ftlc-plugins --libc=system -c -fobject-code sum.c -o sum.o
gcc use_sum.c sum.o -o use_sum && ./use_sum     # sum 6
```

- All files made by FTLC must come from the same version.
- Nothing is inlined across files, so a program can be slower than one built whole.
- With `-c`, `-nostdlib` changes nothing, as with gcc: the file is for the system's C library.
- Not together with a program's own `malloc` in a `.o` file. The files have no debug information.

## ARM64

All of the above works on ARM64 Linux too. The differences:

- **long double** has 128 bits in other compilers' code there, and double's 64 in FTLC's. One that is passed to or returned from the other
  side's functions is converted, also by printf, scanf and C++'s streams. One that both sides would have in memory (behind a pointer or a
  reference, in an array or a class, or thrown) is refused by the compiler. Where only the run can tell, in a call through a pointer
  or a virtual function, the program stops with a message. Inside FTLC's own code there is no such limit.
- `scanf` reads a `long double` only if FTLC's code calls it directly.
- A `long double _Complex` or `std::complex<long double>` can't be passed to other compilers' functions by value.
- An object can't be given to other compilers' functions if a virtual function of its class takes a `long double` by reference.
- FTLC has no inline assembly for ARM64, so a program with `-nostdlib` can't make system calls by itself. Libraries work.

## macOS

On macOS the plugin works on Apple's processors. A program that is linked with other files always uses the system's libraries there: the C
library and, for C++, clang's library libc++, both with Apple's own headers. So `--libc=system`, `-fabi=gnu` and `-stdlib=libc++` needn't be
given. They are on with a library on the command line, with `.o` files of other compilers, and with `-shared`, `-rdynamic` and
`-c -fobject-code`. Apple's SDK has to be installed: `xcode-select --install`.

```sh
clang++ -shared animal.cpp -o libanimal.dylib
ftlc-plugins duck.cpp ./libanimal.dylib -o duck && ./duck     # quack from 2 legs
clang++ -std=c++20 -c words.cpp -o words.o
ftlc-plugins count.cpp words.o -o count && ./count     # 3 words, then caught: no text
ftlc-plugins -shared words.cpp -o libwords.dylib
clang++ -std=c++20 count.cpp ./libwords.dylib -o count && ./count     # 3 words, then caught: no text
```

- Libraries are `.dylib` files. The `.tbd` files of the SDK, which stand for the system's own, work too.
- clang's options for them: `-dynamiclib` (the same as `-shared`), `-bundle`, `-install_name NAME`, `-current_version X.Y.Z`,
  `-compatibility_version X.Y.Z` and `-undefined dynamic_lookup`.
- `-stdlib=ftlc` takes FTLC's C++ library instead. Its types and exceptions can't be passed to clang's code. Its error numbers are Linux's:
  compare `errno` with the names of `<errno.h>`, not with `std::errc`. `<cerrno>`, `<cfenv>`, `<clocale>` and `<csignal>` are refused with it.
- `--own=NAMES` keeps single functions of FTLC's C library.
- The plugin links `.o` and `.a` files itself, without Apple's linker. Files with Objective-C or Swift code are refused.
- Apple's linker takes the files that `-c -fobject-code` writes, as it does clang's.
- Not there: `-nostdlib`, `--own=memory`, and a `thread_local` reference that another file defines.
- Objects at file scope with constructors: those of other compilers' `.o` files are constructed before those of FTLC's sources, whatever
  their order on the command line.
- `long double` is the same as `double` for all compilers there, so its limits on ARM64 Linux don't exist.
- `-framework NAME`, `-F DIR` and `-iframework DIR` work as with clang, and so do `-target arm64-apple-macosX.Y`, `-mmacosx-version-min=X.Y`
  and `-isysroot DIR` or `$SDKROOT`.
- Apple's headers declare functions that take blocks. FTLC reads the types of blocks, `void (^name)(int)`, so such functions can be called with
  a null pointer or with a block from other code. It can't compile a block (`^{ ... }`) or call one.

## iOS

On a Mac with Xcode, the plugin also compiles for iPhones and for Xcode's simulator. The options are clang's: `-target arm64-apple-ios17.0` or
`-target arm64-apple-ios17.0-simulator`, or the SDK, with `-isysroot DIR` or `$SDKROOT`. Everything of [macOS](#macos) applies.

```sh
ftlc-plugins -target arm64-apple-ios17.0-simulator hello.cpp -framework CoreFoundation -o hello
xcrun simctl spawn booted ./hello
```

Xcode builds an app with it when its C and C++ files are to be compiled by `ftlc-plugins`. clang still calls Apple's linker, and Xcode does
the rest: storyboards, `Info.plist` and signing.

```sh
xcodebuild -scheme App -destination 'generic/platform=iOS Simulator' ARCHS=arm64 \
    CC=$PWD/ftlc-plugins CPLUSPLUS=$PWD/ftlc-plugins LD=clang LDPLUSPLUS=clang++ OTHER_CFLAGS=-Wno-unknown-warning-option
```

- The system's libraries are always used, and `-c` always writes machine code, as Apple's linker reads the files.
- Xcode's header maps are read. Its options for modules, for its index and for the form of messages are accepted and change nothing.
- Objective-C and Swift files still need their own compilers. `CC` and `CPLUSPLUS` are for all files of a target, so the C++ code of an app that
  has both belongs in a target of its own.

## Windows

On Windows, on x86-64, the plugin makes `.obj` files from C and C++, and DLLs from C, that work with Microsoft's compiler and linker. In the
command prompt of Visual Studio it finds Microsoft's C headers, by the variable `INCLUDE`:

```cpp
// names.cpp
#include <windows.h>
#include <iostream>
#include <stdexcept>
#include <string>

std::string computer() {
    char name[MAX_COMPUTERNAME_LENGTH + 1];
    DWORD n = sizeof name;
    if (!GetComputerNameA(name, &n)) throw std::runtime_error("no name");
    return {name, n};
}

int main() {
    try {
        std::cout << "This is " << computer() << std::endl;
    } catch (const std::exception& e) {
        std::cerr << e.what() << std::endl;
    }
}
```

```bat
ftlc-plugins -O2 -c -fobject-code names.cpp -o names.obj
link names.obj
names
```

- The C library is Microsoft's. The `.obj` file names the static one for the linker, as `cl` does without `/MD`. For the DLL:
  `link names.obj /nodefaultlib:libcmt msvcrt.lib`.
- The types are those of Microsoft's compiler: `long` has 4 bytes, `wchar_t` 2 and `long double` 8, and bit-fields and enumerations are laid
  out as there. `__declspec`, `__int64`, `5i64`, the words for calls such as `__stdcall`, and the functions of `<intrin.h>` are known.
- The C++ library is FTLC's. Its classes, and exceptions, pass between FTLC's own files, but not to and from C++ code of Microsoft's compiler. C
  code between two of FTLC's files doesn't see an exception: it goes on, and FTLC's code that called it then gets the exception.
- What C++ code of both compilers can share is interfaces: classes that have nothing but virtual functions with different names, and
  no virtual destructor, as Windows' COM has them (`IUnknown`, `IStream`). Either side can implement them and call the other's.
- `<cerrno>`, `<cfenv>`, `<clocale>` and `<csignal>` are refused, as FTLC's have Linux's numbers: include `<errno.h>` and so on. Functions in
  `std` such as `std::mktime` are FTLC's.
- `setjmp` is refused. A function that Microsoft's library doesn't have, such as `getline` for a `FILE`, is reported by the linker.

Without `INCLUDE`, or with `-nostdlib`, there are no C headers. Then the program declares the functions it uses itself, as FTLC's `<stdio.h>`
and the like describe FTLC's library:

```c
// sum.c
int printf(const char*, ...);
void print_sum(int n, const int* v) {
    int s = 0;
    for (int i = 0; i < n; i++) s += v[i];
    printf("sum %d\n", s);
}
```

```bat
ftlc-plugins -O2 -nostdlib -c -fobject-code sum.c -o sum.obj
cl use_sum.c sum.obj
use_sum
```

A DLL, with the functions it offers marked as for Microsoft's compiler:

```c
// area.c
__declspec(dllexport) long area(long a, long b) { return a * b; }
```

```bat
ftlc-plugins -O2 -nostdlib -shared area.c -o area.dll
```

That writes no `area.lib`. Microsoft's linker makes both from an `.obj` file:

```bat
ftlc-plugins -O2 -c -fobject-code area.c -o area.obj
cl /LD area.obj
```

- Without `-c -fobject-code` and `-nostdlib`, a program has FTLC's C library and FTLC's types: `long` has 8 bytes. Such a program, in C or C++,
  can name DLLs on the command line: `ftlc-plugins main.c area.dll`. Declare a `long` of the DLL's as `int` there.
- Without any `dllexport`, a DLL offers all its functions. With `-nostdlib -shared` it has the functions of FTLC's library that only compute, but
  none for `wchar_t`, and no C++.
- With `-nostdlib`, headers without functions can be included, such as `<stddef.h>`, `<stdint.h>` and `<limits.h>`. Others are refused, also in a
  part that `#if` leaves out.
- `DllMain` and variables of each thread work. C++ exceptions, `longjmp` and `__try` of Microsoft's compiler get through FTLC's functions.
- FTLC's code uses the thread's slots 46 to 63 of `TlsAlloc`. If another part of the program has one of them already, a DLL of FTLC's isn't
  loaded. With `.obj` files the program ends at its start.
- Not there: `.obj` and `.lib` files on FTLC's command line, and programs or DLLs with Microsoft's C library in one step: `link` makes them.
