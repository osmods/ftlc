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
    .driver = {
        .on = true,
        .option = [](Options&, int, char** argv, int& i) {
            const StringView a = argv[i];
            if (!a.starts_with("--build-number=")) return false;
            build_number = std::atoll(argv[i] + 15);
            return true;
        },
        .key = [](Hasher& h) { h.add_u64(u64(build_number)); },
    },
    .calls = {
        .on = true,
        .make = [](Parser& p, Func* f, Vec<Expr*>&, SrcLoc) -> Expr* {
            if (interner().name(f->name) != "build_number") return nullptr;
            return static_cast<PluginParser&>(p).literal(build_number);
        },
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

## How FTLC asks a plugin

The hooks are sorted by topic. A topic is a struct in `src/plugin/hooks.h` with `on` and the functions that belong together. In FTLC's source
there are only two forms.

FTLC asks the plugin, in the place where its own way would follow:

```cpp
if (Plugin::classes.on) return Plugin::classes.store(*this, cls, obj);
```

Or FTLC itself does something else when a topic is on. If several places need the same condition, it is a function with a name:

```cpp
// What an object has to say its class: the class's number, or the address of its table.
static Type* class_word() { return Plugin::classes.on ? long_type : int_type; }
```

Without plugins the topics are constants that are off, so the compiler drops these places from an ordinary `ftlc`. To find all places
of a topic, search for its name: `grep -rn 'Plugin::classes' src`.

## Rules

- Set the topics you need in a `Plugin::Hooks` and register it with `.hooks` in `FTLC_PLUGIN`. Only one plugin of a compiler can have
  hooks: with two, the compiler stops when it starts.
- A topic does nothing until it is on. Set `.on = true` in the table, or `Plugin::TOPIC.on` later if it depends on an option: in
  `driver.option`, `driver.options` or `driver.flags`.
- A `Hook` may be left out: FTLC then does what it does without plugins. A `Must` has to be there when its topic is on; the compiler
  stops if it isn't.
- To use the parser's own functions, derive a class from `Parser`. It has to be called `PluginParser` and be in an unnamed
  namespace in `Ftl`, as in the example: `Parser` names it as a friend.
- `plugin.as<T>()` of a `Program` or an `IR::Module` is the plugin's own data for it, a `T` that is made when it is first
  asked for.
- If an option changes the result, add it to the `Hasher` in `driver.key`. Otherwise `--cache` can return a program that was built
  with another value.

## Topics

The parameters and the exact meaning of each hook are in `src/plugin/hooks.h`, in the same order.

| Topic | What it means | Hooks | Asked in |
|---|---|---|---|
| `driver` | The command line and the build cache | `option`, `options`, `flags`, `key` | `main.cpp` |
| `source` | The program's text before it is parsed, and attributes of your own | `tokens`, `attribute`, `attributed` | `lexer.h`, `parse_decls.cpp`, `parser.cpp`, `sema_classes.cpp` |
| `whole` | The program or module as a whole, from the end of its parse to the file | `finish`, `finished`, `start_code`, `globals`, `functions`, `link`, `code`, `image` | `codegen.cpp`, `elf.cpp`, `lower.cpp`, `parser.cpp`, `sema_funcptr.cpp` |
| `calls` | Calls of functions by their names | `target`, `make`, `builtin`, `stdio` | `inline.cpp`, `lower.cpp`, `parse_exprs.cpp`, `sema_library.cpp`, `sema_overload.cpp` |
| `function_pointers` | A pointer to a function is its address. Normally it is a number that FTLC gives the function. | `put`, `variable`, `number`, `dispatcher`, `call_variadic`, `next_argument`, `address`, `constant_load`, `position` | `ast.h`, `elf.cpp`, `licm.cpp`, `lower.cpp`, `main.cpp`, `parse_init.cpp`, `parser.cpp`, `sema_arith_ext.cpp`, `sema_consteval.cpp`, `sema_funcptr.cpp`, `sema_library.cpp` |
| `shared` | What is written is linked with other files when it is loaded | `declared`, `elsewhere`, `address`, `live`, `thread_local_call`, `stays_call` | `backend.h`, `codegen.cpp`, `elf.cpp`, `lower.cpp`, `parse_decls.cpp`, `parse_stmts.cpp`, `parser.cpp`, `parser_impl.h`, `sema_classes.cpp` |
| `objects` | `-c` writes machine code, not the source for a later link | `write` | `codegen.cpp`, `main.cpp` |
| `object_link` | Linking such files | `files` | `main.cpp` |
| `names` | What the name of a class, function or variable says to other files | `type`, `inline_member`, `static_member`, `function_instance`, `variable_instance`, `constant_instance`, `constant_object`, `specialized`, `late_value`, `type_info` | `parse_decls.cpp`, `sema_classes.cpp`, `sema_templates.cpp` |
| `instantiation` | Explicit instantiation: `template int f<int>(int);` | `declaration`, `function`, `instance`, `specialization`, `asked`, `asked_member` | `parse_decls.cpp`, `parser_impl.h`, `sema_classes.cpp`, `sema_templates.cpp` |
| `classes` | An object holds the address of its class's table, not its class's number | `store`, `place`, `finish` | `parser_impl.h`, `sema_classes.cpp` |
| `callables` | A `std::function` holds the address of a record, not its callable's number | `value`, `entry` | `sema_funcptr.cpp` |
| `exceptions` | An exception in flight is known by something that other files know too | `alloc`, `number`, `may_raise`, `current`, `finish` | `lower.cpp`, `parser_impl.h`, `sema_exceptions.cpp` |
| `abi` | The layout of classes of g++ and clang (the Itanium C++ ABI), and what goes with it | `place_virtual_bases`, `primary_base`, `new_slot`, `virtual_base`, `pass_tables`, `enter_tables`, `part`, `adjusted_this`, `caught_base`, `type_id`, `delete_object`, `static_guard`, `labelled` | `parse_decls.cpp`, `parser.cpp`, `parser_state.cpp`, `sema_classes.cpp`, `sema_consteval.cpp`, `sema_exceptions.cpp`, `sema_overload.cpp` |
| `member_pointers` | Pointers to members as g++ and clang have them | `inside`, `nulls`, `put`, `call`, `cast`, `load`, `store`, `set_null` | `ast.h`, `lower.cpp`, `parse_decls.cpp`, `parse_init.cpp`, `sema_classes.cpp`, `sema_funcptr.cpp` |
| `exact_words` | The exact words of a template's declaration, for the names of its instances | `lost`, `decltype_`, `array_size`, `argument`, `auto_`, `constraints` | `parse_decls.cpp`, `parser_impl.h`, `sema_templates.cpp` |
| `library` | The C++ library is in the program's own headers, not FTLC's | `opened`, `unit`, `predefined`, `builtin_function`, `owns`, `beside`, `coroutine_handle`, `ordering_kind`, `ordering_in`, `ordering_out` | `diagnose.cpp`, `include_expand.cpp`, `main.cpp`, `parse_decls.cpp`, `parse_exprs.cpp`, `parser_impl.h`, `parser_state.cpp`, `preprocess.cpp`, `sema_classes.cpp`, `sema_consteval.cpp`, `sema_overload.cpp`, `sema_templates.cpp` |
| `library_exceptions` | That library throws, counts and frees the exceptions | `thrown`, `rethrow`, `begin_catch`, `caught`, `end_catch`, `hold`, `release`, `held`, `rethrow_held`, `bad_typeid` | `parse_exprs.cpp`, `parser_impl.h`, `sema_classes.cpp`, `sema_exceptions.cpp` |
| `complex_types` | Complex types that FTLC doesn't have | `is`, `type`, `make`, `convert`, `function` | `parser_impl.h`, `sema_arith_ext.cpp`, `sema_library.cpp` |
| `float128` | `__float128` is another type than `_Float128` | `type`, `retyped` | `ast.h`, `sema_arith_ext.cpp` |

Some topics are meant to be used together: `abi` with `classes`, and `library_exceptions` with `library` and `exceptions`. A few topics also have data that
the plugin sets, such as `whole.other_malloc` or `library.std_ns`.

## When the hooks are called

For one command, in this order:

1. `driver`: `option` for each argument, then `options`, `key` (with `--cache`) and `flags`.
2. `source.tokens` with each source text, then the hooks for declarations, calls, classes and exceptions while it is parsed.
3. `whole.finish` when the program is parsed, again and again until it returns false, then `finished` and `start_code`.
4. `whole.globals` when the module has its variables, `functions` when it has its functions.
5. `whole.link` before the executable is laid out, `code` when its code stands, `image` before it is written.

## Tests

`plugins/hook-tests` tests the hooks: a plugin that prints which hooks are called, and small programs that say what it
should print. Run it after a change to FTLC or to `hooks.h`:

```sh
echo '#include "hook-tests/hook-tests.cpp"' > plugins/ftlc_plugins.inc
sh plugins/build.sh
bash plugins/hook-tests/run.sh
```

The last line counts the runs and the failures. The same compiler shows where a hook is called in a program of yours:
`./ftlc-plugins --hook=calls.make file.cpp -o file`
prints the functions whose calls the hook `calls.make` gets, those of FTLC's runtime too.
