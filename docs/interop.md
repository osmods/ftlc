# Working with other compilers' code

The plugin `plugins/interop` lets programs built with FTLC work together with code from gcc, g++ and clang. It is for x86-64 Linux.

Build a compiler with it ([plugins](plugins.md) has more on that):

```sh
echo '#include "interop/interop.cpp"' > plugins/ftlc_plugins.inc
sh plugins/build.sh
```

The examples below call it `ftlc-plugins`. Without the options on this page it compiles as `ftlc` does.

| Option | What it does |
|---|---|
| `-freal-function-pointers` | Function pointers are code addresses |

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
