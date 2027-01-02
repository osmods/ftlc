# Working with other compilers' code

The plugin `plugins/interop` lets programs built with FTLC work together with code from gcc, g++ and clang. It is for x86-64 Linux.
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
