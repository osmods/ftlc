# Plugin hooks

A [plugin](plugins.md) can also change what the compiler itself does: how a call is compiled, how a class is laid out,
what a function is called in the compiled file, what is written into the executable. It does that with hooks: functions
of the plugin that FTLC calls at certain points while it compiles.

Use hooks only for what literals, imports and attributes can't do. They work on the compiler's own data, so you have to
know FTLC's source to write them, and a new version of FTLC may need changes to your plugin.

## Example

This plugin adds the option `--build-number=N` and replaces every call of `build_number()` with that number:

```cpp
#include "plugin/plugin.h"
namespace Ftl {
namespace {
i64 build_number = 0;

struct PluginParser : Parser {  // a class of this name may use what is private in the parser
    Expr* literal(i64 n) { return int_lit(n, int_type); }
};

constexpr Plugin::Hooks build_number_hooks = {
    .option = [](Options&, int, char** argv, int& i) {
        const StringView a = argv[i];
        if (!a.starts_with("--build-number=")) return false;
        build_number = std::atoll(argv[i] + 15);
        return true;
    },
    .key = [](Hasher& h) { h.add_u64(u64(build_number)); },
    .call = [](Parser& p, Func* f, Vec<Expr*>&, SrcLoc) -> Expr* {
        if (interner().name(f->name) != "build_number") return nullptr;
        return static_cast<PluginParser&>(p).literal(build_number);
    },
};
}
}
FTLC_PLUGIN({.name = "build-number", .hooks = &Ftl::build_number_hooks})
```

Save it as `plugins/build_number.cpp` and build a compiler with it:

```sh
echo '#include "build_number.cpp"' > plugins/ftlc_plugins.inc
sh plugins/build.sh
```

A program for it:

```c
#include <stdio.h>
int build_number(void);
int main(void) { printf("build %d\n", build_number()); }
```

`./ftlc-plugins --build-number=7 main.c -o main && ./main` prints `build 7`.

## Rules

- `Ftl::Plugin::Hooks` in `src/plugin/hooks.h` is a table of functions. Set those you need and register the table with
  `.hooks` in `FTLC_PLUGIN`. Only one plugin of a compiler can have hooks: with two, the compiler stops when it starts.
- Most hooks do nothing until their switch is on (next section). Set the switch in `option`, `options` or `flags`. A hook
  whose default in `hooks.h` is `nullptr` has no usual behavior: if its switch is on and FTLC gets there, it has to be set.
- To use the parser's own functions, derive a class from `Parser`. It has to be called `PluginParser` and be in an unnamed
  namespace in `Ftl`, as in the example: `Parser` names it as a friend.
- `plugin.as<T>()` of a `Program` or an `IR::Module` is the plugin's own data for it, a `T` that is made when it is first
  asked for.
- If an option changes the result, add it to the `Hasher` in `key`. Otherwise `--cache` can return a program that was built
  with another value.
- Where FTLC calls a hook is marked `FTLC_HOOK(...)` in its source. Without plugins that is empty, so a hook costs nothing
  in an ordinary `ftlc`.

## Switches

Variables in `Ftl::Plugin`, all off at the start:

| Switch | What it means |
|---|---|
| `fn_addresses` | A pointer to a function is its address. Normally it is a number that FTLC gives the function. |
| `dynamic_image` | What is written is linked with other files when it is loaded. |
| `class_tables` | Objects, exceptions and callables hold the address of a record, not a number of the program. |
| `itanium` | Classes, names and pointers to members are those of g++ and clang (the Itanium C++ ABI). |
| `other_std` | The C++ library is in the program's own headers, not FTLC's. |
| `objects` | `-c` writes machine code, not the source for a later link. |
| `other_malloc` | `malloc` isn't FTLC's, as if the program defined its own. |

Further ones, such as `naming`, `overrider` and `image_headers`, are for single hooks and explained in `hooks.h`.

## When the hooks are called

For one command, in this order:

1. `option` for each argument, then `options`, `key` (with `--cache`) and `flags`.
2. `tokens` with each source text, then the hooks for declarations, calls, classes and exceptions while it is parsed.
3. `finish` when the program is parsed, again and again until it returns false.
4. `globals` when the module has its variables, `functions` when it has its functions.
5. `link` before the executable is laid out, `code` when its code stands, `image` before it is written.

## All hooks

The parameters and the exact meaning of each are in `src/plugin/hooks.h`. "Needs" is the switch that has to be on.

| Topic | Needs | Hooks |
|---|---|---|
| Command line and cache | | `option`, `options`, `flags`, `key` |
| Source text and attributes | | `tokens`, `attribute`, `attributed` |
| Calls and builtins | | `call`, `callee`, `builtin`, `stdio` |
| More complex number types | | `complex`, `complex_type`, `complex_make`, `to_complex`, `complex_function` |
| Function pointers | `fn_addresses` | `put_function`, `function_var`, `function_of`, `function_addr`, `function_at`, `constant_load`, `dispatcher`, `call_variadic`, `next_argument` |
| Names of other files | `dynamic_image` | `declared`, `elsewhere`, `global_addr`, `thread_local_call`, `stays_call`, `live` |
| Names of classes, members and templates | `class_tables` | `named`, `member`, `instance`, `specialized`, `late_value`, `type_info` |
| Explicit instantiation | `class_tables` | `instantiate`, `instantiate_function`, `instantiate_template`, `instantiated` |
| Class tables | `class_tables` | `store_class`, `class_place`, `finish_classes`, `finished`, `start_code` |
| Exceptions and `std::function` | `class_tables` | `exc_alloc`, `exc_number`, `exc_current`, `exc_finish`, `may_raise`, `callable`, `callable_entry` |
| Class layout and construction | `itanium` | `place_virtual_bases`, `primary_base`, `new_slot`, `virtual_base`, `pass_tables`, `enter_tables`, `part` |
| `this`, `typeid`, `delete`, statics | `itanium` | `adjusted_this`, `type_id`, `delete_object`, `caught_base`, `static_guard`, `labelled` |
| Pointers to members | `itanium` | `has_member_pointer`, `member_nulls`, `member_data`, `member_call`, `member_cast`, `load_member`, `store_member`, `null_members` |
| `__float128` | `itanium` | `float128_type`, `retyped` |
| Exact words of a template | `naming` | `exact_decltype`, `exact_size`, `exact_value`, `exact_auto`, `exact_constraints` |
| Another C++ library | `other_std` | `unit`, `predefined`, `std_handle`, `ordering_kind`, `ordering_in`, `ordering_out`, `builtin_function`, `of_library`, `beside_library` |
| Its exceptions | `other_std` | `exc_thrown`, `exc_rethrow`, `exc_count`, `exc_begin_catch`, `exc_end_catch`, `exc_caught`, `exc_held`, `exc_rethrow_held`, `exc_bad_typeid` |
| The whole program | | `finish`, `globals`, `functions` |
| Files that are written | | `link`, `code`, `image`, `link_objects`; `object` needs `objects` |

## Tests

`plugins/hook-tests` tests the hooks: a plugin that prints which hooks are called, and small programs that say what it
should print. Run it after a change to FTLC or to `hooks.h`:

```sh
echo '#include "hook-tests/hook-tests.cpp"' > plugins/ftlc_plugins.inc
sh plugins/build.sh
bash plugins/hook-tests/run.sh
```

The last line counts the runs and the failures. The same compiler shows where a hook is called in a program of yours:
`./ftlc-plugins --hook=call file.cpp -o file` prints the functions
whose calls the hook `call` gets, those of FTLC's runtime too.
