# Tests of the plugin hooks

This directory tests the hooks in `src/plugin/hooks.h`, by which a plugin can change the compiler
([docs/plugin-hooks.md](../../docs/plugin-hooks.md)). It isn't a plugin to use.

Run them from the top directory after a change to FTLC or to `hooks.h`:

```sh
echo '#include "hook-tests/hook-tests.cpp"' > plugins/ftlc_plugins.inc
sh plugins/build.sh
bash plugins/hook-tests/run.sh
```

The last line gives the result: `96 runs, 0 failed`. `run.sh words.cpp` runs the cases of one file. `FTLC=path` names another compiler
than `./ftlc-plugins`; it has to be built with this plugin and no other that has hooks.

## How it works

`hook-tests.cpp` is a plugin that has every hook and prints when FTLC calls one, and with what. It adds three options:

| Option | What it does |
|---|---|
| `--hook=TOPIC.NAME[:TEXT]` | Prints each different call of the hook (only those whose line has TEXT) |
| `--stop=TOPIC.NAME[:TEXT]` | The same, and ends the compiler there |
| `--on=TOPIC` | Turns a topic on, such as `abi` |

Some hooks also change something when they are watched, so that a test can see that FTLC uses the answer: `effects` in `hook-tests.cpp`.

The other files have the cases:

| File | Topics |
|---|---|
| `base.cpp`, `numbers.c` | `driver`, `source`, `whole`, `calls`, `object_link`, `complex_types` |
| `functions.cpp` | `function_pointers` |
| `classes.cpp` | `names`, `instantiation`, `classes`, `callables`, `exceptions` |
| `layout.cpp` | `abi`, `member_pointers`, `float128` |
| `words.cpp` | `exact_words` |
| `standard.cpp` | `library`, `library_exceptions` |
| `library.cpp` | `shared`, `objects` |

## Adding a case

A case is a small program with its options and the expected output in front:

```cpp
//: --on=function_pointers --stop=function_pointers.put
//= function_pointers.put table
int one(int x) { return x; }
int (*table)(int) = one;
int main() {}
```

- `//:` begins a run and has the compiler's options. Several runs can share one program.
- `//=` is a line that the compiler, and then the program, has to print.

A new hook needs a line `HOOK(name)` at its topic in `hook-tests.cpp` and at least one case. Without a case, `run.sh` fails with
`no case for NAME`.
