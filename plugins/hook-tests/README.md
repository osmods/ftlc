# Tests of the plugin hooks

This directory tests the hooks in `src/plugin/hooks.h`, by which a plugin can change the compiler
([docs/plugin-hooks.md](../../docs/plugin-hooks.md)). It isn't a plugin to use.

Run them from the top directory after a change to FTLC or to `hooks.h`:

```sh
echo '#include "hook-tests/hook-tests.cpp"' > plugins/ftlc_plugins.inc
sh plugins/build.sh
bash plugins/hook-tests/run.sh
```

The last line gives the result: `101 runs, 0 failed` (on macOS 99). `run.sh words.cpp` runs the cases of one file. `FTLC=path` names another compiler
than `./ftlc-plugins`; it has to be built with this plugin and no other that has hooks. With `SYSTEM=windows` only the cases for Windows
run, also elsewhere with a compiler that makes Windows programs: they end before the program would start.

## How it works

`hook-tests.cpp` is a plugin that has every hook and prints when FTLC calls one, and with what. It adds four options:

| Option | What it does |
|---|---|
| `--hook=TOPIC.NAME[:TEXT]` | Prints each different call of the hook (only those whose line has TEXT) |
| `--stop=TOPIC.NAME[:TEXT]` | The same, and ends the compiler there |
| `--on=TOPIC` | Turns a topic on, such as `abi` |
| `--without=classes.store` | Leaves that hook out, for the message about a missing one |

Most hooks also do something when they are watched, so that the program's output shows that FTLC uses the answer. For example, a pointer to a
function is `0x100000 + 16 * its number`, and virtual calls compare the addresses of tables. `effects` in `hook-tests.cpp` has all of it.

With `--stop` a case shows only that FTLC calls the hook, and when. 15 runs are like that, because what follows needs more than a test:
another C++ library, or a plugin that keeps what it read.

The other files have the cases:

| File | Topics |
|---|---|
| `base.cpp`, `numbers.c` | `driver`, `source`, `whole`, `calls`, `object_link`, `complex_types` |
| `functions.cpp` | `function_pointers`, which `layout.cpp` uses too |
| `classes.cpp` | `names`, `instantiation`, `classes`, `callables`, `exceptions` |
| `layout.cpp` | `abi`, `member_pointers`, `float128` |
| `words.cpp` | `exact_words` |
| `standard.cpp` | `library`, `library_exceptions` |
| `library.cpp` | `shared`, `objects` |
| `types.c` | `c_types` |

`rt` has a C function for the runtime.

## Adding a case

A case is a small program with its options and the expected output in front:

```cpp
//: --hook=calls.make:answer
//= calls.make answer
//= 42
extern "C" int printf(const char*, ...);
int answer() { return 1; }
int main() { printf("%d\n", answer()); }
```

- `//:` begins a run and has the compiler's options. Several runs can share one program. `NAME=VALUE` in front of the options sets a
  variable of the environment, and `ONLY=macos`, `ONLY=linux` or `ONLY=windows` leaves it out on the other systems.
- `//=` is a line that the compiler, and then the program, has to print.
- `//! 1` is the status with which the run has to end, if it isn't 0.

A new hook needs a line `HOOK(name)` at its topic in `hook-tests.cpp` and at least one case. Without a case, `run.sh` fails with
`no case for NAME`.
