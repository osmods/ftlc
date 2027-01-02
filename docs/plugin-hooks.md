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

### One that writes code

This one adds `--zero-malloc`, which turns every `malloc(n)` into `calloc(1, n)`. The new call is made of the same expressions as the
parser's own, with the parser's own functions. The topic `calls` is only on if the option is given:

```cpp
#include "plugin/plugin.h"
namespace Ftl {
namespace {

struct PluginParser : Parser {
    // calloc(1, size) as an expression, or null if the program doesn't declare calloc.
    Expr* zeroed(Expr* size, SrcLoc loc) {
        const Entry* e = lookup(interner().intern("calloc"));
        if (!e || e->kind != EntryKind::Func) return nullptr;
        Vec<Expr*> args = {int_lit(1, long_type), size};
        return call_func(static_cast<Func*>(e->p), std::move(args), loc);
    }
};

constexpr Plugin::Hooks zero_malloc_hooks = {
    .driver = {
        .on = true,
        .option = [](Options&, int, char** argv, int& i) {
            return StringView(argv[i]) == "--zero-malloc" && (Plugin::calls.on = true);
        },
    },
    .calls = {
        .make = [](Parser& p, Func* f, Vec<Expr*>& args, SrcLoc loc) -> Expr* {
            if (interner().name(f->name) != "malloc" || args.size() != 1) return nullptr;
            return static_cast<PluginParser&>(p).zeroed(args[0], loc);
        },
    },
};
}
}
FTLC_PLUGIN({.name = "zero-malloc", .hooks = &Ftl::zero_malloc_hooks})
```

`f` is the function that the program calls, `args` are its arguments. The functions for expressions are in `src/front/parser_impl.h`:
`int_lit` for a number, `var_ref` for a variable, `bin`, `un` and `assign` for operators, `cast` for a conversion, `comma` for two
expressions in a row, `call_func` for a call.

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

## Functions for the programs

C functions that the compiled programs need go into `plugins/NAME/rt`, where `plugins/build.sh` finds them. `rt/order.txt` lists the files,
one per line. A hook loads a function with `demand_records(interner().intern("NAME"))`, if `lx_.lib_load` is set, and then calls it with
`rt_call("NAME", {args}, loc)`. Only those that are called get into a program.

C++ goes in front of the program's own text, in `source.tokens`. `lex(TEXT, result)` makes its tokens. Without the last one, which marks the
end, they are inserted at `from`, with the line and column where errors in them are to be shown. `effects` in
`plugins/hook-tests/hook-tests.cpp` has an example.

## Rules

- Set the topics you need in a `Plugin::Hooks` and register it with `.hooks` in `FTLC_PLUGIN`. Only one plugin of a compiler can have
  hooks: with two, the compiler stops when it starts.
- A topic does nothing until it is on. Set `.on = true` in the table, or `Plugin::TOPIC.on` later if it depends on an option: in
  `driver.option`, `driver.options` or `driver.flags`. `driver.flags` is too late for `object_link` and `library`, and for anything that
  `driver.key` looks at.
- A `Hook` may be left out: FTLC then does what it does without plugins. A `Must` has to be there when its topic is on: the compiler
  ends with an error that names the topic when it needs one that isn't.
- To use the parser's own functions, derive a class from `Parser`. It has to be called `PluginParser` and be in an unnamed
  namespace in `Ftl`, as in the example: `Parser` names it as a friend. For the other stages there are `IR::PluginLowerer`,
  `Backend::PluginFuncGen` and `Backend::PluginExecutable`, in the same way.
- Hooks with an `IR::Lowerer` or a `Backend::FuncGen` are called from several threads at once. They may read the plugin's data, but
  need a lock to change it.
- A call whose `bit_offset` is `Expr::never_inline_call` is never inlined. That needs the topic `calls`.
- `plugin.as<T>()` of a `Program` or an `IR::Module` is the plugin's own data for it, a `T` that is made when it is first
  asked for.
- `--cache` knows the command line. If the result depends on anything else, such as a file the plugin reads or the environment, add
  that to the `Hasher` in `driver.key`. Otherwise a program can come back that was built with the old content.

## Topics

The [reference](#reference) below describes each hook. Its parameters are in `src/plugin/hooks.h`, in the same order.

| Topic | What it means | What it makes possible | Hooks |
|---|---|---|---|
| `driver` | The command line and the build cache | Options of your own | `option`, `options`, `flags`, `key` |
| `source` | The program's text before it is parsed, and attributes of your own | Attributes such as `visibility`; a word of the program that means something else; types written like pointers; suffixes of numbers | `tokens`, `number`, `attribute`, `attributed`, `pointer` |
| `whole` | The program or module as a whole, from the end of its parse to the file | Functions, data and parts of the executable that FTLC doesn't make | `finish`, `finished`, `start_code`, `globals`, `functions`, `link`, `code`, `image` |
| `calls` | Calls of functions by their names | Calls that go elsewhere, or become other code | `target`, `make`, `builtin`, `stdio` |
| `function_pointers` | A pointer to a function is its address. Normally it is a number that FTLC gives the function. | Callbacks between FTLC's code and that of other compilers | `put`, `variable`, `number`, `dispatcher`, `call_variadic`, `next_argument`, `address`, `constant_load`, `position` |
| `shared` | The output is a shared library, or a program that uses some | Shared libraries, and programs that use them | `declared`, `elsewhere`, `thread_object`, `address`, `live`, `thread_local_call`, `stays_call`; for macOS `plan`, `section`, `fill`; for Windows `fill_pe` |
| `objects` | `-c` writes machine code, not the source for a later link | `.o` files that any linker can link | `write` |
| `object_link` | Linking such files | `.o` and `.a` files of other compilers in a program | `files` |
| `names` | What the name of a class, function or variable says to other files | Functions and classes that other compilers' files find by name | `type`, `inline_member`, `static_member`, `function_instance`, `variable_instance`, `constant_instance`, `constant_object`, `specialized`, `late_value`, `type_info` |
| `instantiation` | Explicit instantiation: `template int f<int>(int);` | Libraries that export instances of their templates | `declaration`, `function`, `instance`, `specialization`, `asked`, `asked_member` |
| `classes` | An object holds the address of its class's table, not its class's number | Objects with virtual functions that pass from one separately built file to another | `store`, `place`, `finish` |
| `callables` | A `std::function` holds the address of a record, not its callable's number | The same for a `std::function` | `value`, `entry` |
| `exceptions` | An exception in flight is known by something that other files know too | Exceptions thrown in one separately built file and caught in another | `alloc`, `number`, `may_raise`, `current`, `finish` |
| `abi` | The layout of classes of g++ and clang (the Itanium C++ ABI), and what goes with it | Classes shared with code of g++ or clang | `place_virtual_bases`, `primary_base`, `new_slot`, `virtual_base`, `pass_tables`, `enter_tables`, `part`, `adjusted_this`, `caught_base`, `type_id`, `delete_object`, `static_guard`, `labelled` |
| `member_pointers` | Pointers to members as g++ and clang have them | Pointers to members shared with such code | `inside`, `nulls`, `put`, `call`, `cast`, `load`, `store`, `set_null` |
| `exact_words` | The exact words of a template's declaration, for the names of its instances | The names g++ gives to instances, which repeat the template's declaration | `lost`, `decltype_`, `array_size`, `argument`, `auto_`, `constraints` |
| `library` | The C library, or that and the C++ library, is in the program's own headers, not FTLC's | glibc, libstdc++ or libc++ instead of FTLC's library | `opened`, `unit`, `predefined`, `unseen`, `header`, `text`, `builtin_function`, `owns`, `beside`, `ordering_kind`, `ordering_in`, `ordering_out` |
| `library_exceptions` | That library throws, counts and frees the exceptions | Exceptions that libstdc++ and libc++ throw and catch | `thrown`, `rethrow`, `begin_catch`, `caught`, `end_catch`, `hold`, `release`, `held`, `rethrow_held`, `bad_typeid`, `bad_cast` |
| `complex_types` | Complex types that FTLC doesn't have | Complex numbers passed to other C libraries | `is`, `type`, `make`, `convert`, `function` |
| `float128` | `__float128` is another type than `_Float128` | Overloads and names with `__float128`, as in g++ | `type`, `retyped` |
| `c_types` | The program's `long`, `wchar_t`, `long double`, bit-fields and enumerations are those of another compiler | C shared with code of Microsoft's compiler | none, only data |

Some topics also have data: `whole.other_malloc`, `system_threads` and `image_headers`, `instantiation.reading`, `classes.overrider`, `exact_words.of`,
`abi.cookie_start` and `cxx11_pod`, `library.std_ns`, `c_only` and `new_outside`, `float128.own`, `shared.frame_rows`, and all of `c_types`. The plugin sets it; `hooks.h` says what it means.

### What changes without a hook

When a topic is on, FTLC also does a few things differently itself:

| Topic | What FTLC does |
|---|---|
| `function_pointers` | A pointer to a function is never a small number, so a constant one is known only when the program is linked. `--cache` doesn't keep whole programs. |
| `shared` | Variables of each thread are shared with the threads of other files. With `exceptions`, every function expects that an exception of another file can pass. |
| `objects` | No address is computed as a distance from the program's start, and `-fPIC` has an effect with `-c`. |
| `names` | Enumerations of the same name in two functions are two types. |
| `instantiation` | Instances are kept for other files. |
| `classes` | The first word of an object has 8 bytes instead of 4. |
| `exceptions` | A call of any function of the program can come back with an exception. |
| `abi` | The first base with virtual functions is at offset 0. Virtual bases are found through the class's table. Differences of addresses, and an object that points into itself, are constants. |
| `member_pointers` | A pointer to a member function has 16 bytes. |
| `exact_words` | Expressions in the template's declaration are kept as they are written. |
| `library` | Names like `strlen` are the headers' functions. Without `c_only`, FTLC's own `std` is not visible in the program either. Declarations in classes are read when they are needed. |
| `library_exceptions` | The functions for exceptions are taken from the program's declarations. |
| `complex_types` | `long double _Complex` is a type of its own. |
| `c_types` | The program's own types change, as its data says. FTLC's library keeps its types, so the program needs another C library or none. |

Some topics are meant to be used together: `abi` with `classes`, and `library_exceptions` with `library` and `exceptions`.
## When the hooks are called

For one command, in this order:

1. `driver`: `option` for each argument, then `options`, and `key` with `--cache`.
2. `object_link.files`, if the command links.
3. `library.unit` for each source file, `driver.flags`, and `library.predefined` when a C++ file is preprocessed.
4. `source.tokens` once, with the tokens of all files. Then the hooks for declarations, calls, classes and exceptions while they are
   parsed.
5. `whole.finish` many times from the end of the parse on, also after it returned false, and once more after `finished`. Between them
   `exceptions.current`, `whole.finished` and `whole.start_code`. With `-c` and the topic `objects` off, the command ends here.
6. `whole.globals` when the module has its variables, `functions` when it has its functions.
7. `whole.link` before the executable is laid out, `code` when its code stands, `image` before it is written. With `objects` on,
   `objects.write` comes in place of these three.

`whole.image` is asked only for Linux, `shared.plan`, `shared.section` and `shared.fill` only for macOS, and `shared.fill_pe` only for Windows.
The topics `shared`, `objects` and `function_pointers` need one of the three.

## Words used in the reference

| Word | Meaning |
|---|---|
| `Parser` | The whole front end. It reads the program and makes the syntax tree of it in one pass. |
| `Expr`, `Stmt` | An expression and a statement of that tree. A hook that returns an `Expr*` returns code to put in this place. |
| `Func`, `Var`, `Type` | A function, a variable and a type. `Type::sd` is the `StructDef` of a class. |
| `TemplateDef`, `TArg` | A template, and one argument for it. |
| `IR::Module`, `IR::Inst`, `IR::Lowerer` | The program as FTLC optimizes it, one instruction, and what makes them from the syntax tree. |
| `Backend::FuncGen`, `Backend::Executable` | What writes the machine code of one function, and the whole output. |
| name (`u32`) | An interned word: `interner().name(n)` is its text. |
| token (`usize`) | A place in the program's text. The parser stands at `pos_`; `peek()` is the token there. |
| number of a function | What a function pointer holds in FTLC, instead of an address. Classes, types of exceptions and callables have numbers too. |
| `exc_obj_`, `exc_type_` | The variables with the exception in flight: its object, and the number of its type (0: none). `exc_hobj_` and `exc_htype_` are those of the one being handled. |

## Reference

What each hook gets and has to return. Most also get the `Parser`, the `IR::Lowerer` or the `Backend::FuncGen` they can work with:
see the declaration in `hooks.h`. `SrcLoc` is the place to name in an error message.

"May be left out" means a `Hook`, the others are `Must`. Each hook has a small program in `plugins/hook-tests` that shows when it is called.

### `driver`

May all be left out.

| Hook | When | What it gets and returns |
|---|---|---|
| `option` | For each argument of the command line, before FTLC looks at it. Not for a value that an option before it took | `argv[i]`. True: it is the plugin's. If the option has a value in the next argument, advance `i`. |
| `options` | All arguments are read | The options, which it may still change, and the NN of `-std=c++NN` (0: not given). |
| `flags` | The flags for generated code are set | The flags of the command line, to refuse combinations or to turn topics on. When `.o` files are linked: joined with theirs. |
| `key` | With `--cache`, when the key of the build is computed | The `Hasher`: add everything that changes the result and isn't on the command line. |

### `source`

May all be left out, except `pointer` if `tokens` marks a `*`.

| Hook | When | What it gets and returns |
|---|---|---|
| `tokens` | Once, when all source texts are split into tokens, and their attributes are still there | The tokens, which it may change; the program's own begin at `from`, before them is FTLC's library. `cxx`: it is C++. It may replace them, and insert some at `from`; then it has to clear `lx.marks` (`begin = end = 0`) and move the positions in `lx.pragma_targets` and `lx.plugin_uses`. |
| `number` | For a number that isn't a plain integer such as `12`, `0x1f` or `5ull`, once for each spelling | How it is written in the source. Returns how FTLC writes it, as `5ll` for another compiler's `5i64`, or an empty string if it can stay. |
| `attribute` | For each word in an attribute that FTLC doesn't handle itself, as it does `packed` or `aligned`. In `[[a::b]]` both words are asked; in `__attribute__` the name comes without `__` around it | The word and its token `at`, from where it can read the arguments. A value other than 0 marks the declaration, 0 ignores the word. If several words of a list give a value, the last one counts. |
| `attributed` | A function, a class with a name, or a namespace has such a mark: at each declaration of a function, and where a namespace is first opened. A mark on anything else is ignored without a message | The value, and what has it: a function, a class or the number of a namespace. The other two are null or 0. |
| `pointer` | A declaration has a `*` whose `Token::suffix` was set by `tokens`; the lexer leaves it 0 | The type on its left, for `void (*f)(int)` the function's. Returns the type it makes of that, instead of a pointer to it. |

### `whole`

May all be left out. `other_malloc` says that `malloc` isn't FTLC's, as if the program had its own. `system_threads` says that threads
are made by glibc: on ARM64 it has thread-locals at other places than FTLC. `image_headers` is the number of program headers that `image` will add,
and has to be set before the executable is laid out.

| Hook | When | What it gets and returns |
|---|---|---|
| `finish` | From the end of the parse on, after each round in which FTLC makes the functions that are still missing | True if it changed or added anything. It is called many times, so it must return false when it has nothing to do. |
| `finished` | The program's functions have their bodies | FTLC may still add functions of its own, and calls `finish` once more. |
| `start_code` | The code that runs before `main` is complete and in its order | It may still change that code: `global_init_`, which is null if there is none. |
| `globals` | The module has its global variables, but no functions yet | The module and the program, to add data of its own. |
| `functions` | The module has its functions, not optimized yet | `lowered(f)` gives the module's function for one of the parser, or null if it isn't used. |
| `link` | All machine code is made, nothing is laid out yet | The executable, to add code and data. |
| `code` | The code has its final order | The executable, to fill in what depends on places in the code. |
| `image` | The ELF file is laid out, but not written. Only on Linux | The `Image` with the addresses and sizes of its parts; `at(address)` gives the bytes of an address. |

### `calls`

May all be left out.

| Hook | When | What it gets and returns |
|---|---|---|
| `target` | A call of a known function `f`, also of a member, an operator or a constructor, before the arguments are converted | The function to call instead, or null for `f`. It gets the same arguments; no overload is chosen again. |
| `make` | The same call, when the default arguments are added | The whole call as an expression, or null for an ordinary one. The arguments aren't converted yet: `Parser::call` does that. For a member, the first is already the object's address. |
| `builtin` | At a name that could be a function built into FTLC, also one like `sqrt`, and also without a `(` after it. It may be asked twice for one name | The parser stands at the name. To take it, read the name and its arguments and return the value. Else read nothing and return null. |
| `stdio` | A call of `printf` or `scanf`, or of `fprintf`, `sprintf` or `snprintf` with a string literal as its format, which FTLC would take apart | False: FTLC goes on. True: `made` is the call. For the last three it may be null: an ordinary call of that function. For `printf` and `scanf` it may not be null. |

### `function_pointers`

Constants in the syntax tree still are numbers (`id`) when this topic is on. The hooks turn them into addresses where they get into data
or code. `constant_load` may be left out.

| Hook | When | What it gets and returns |
|---|---|---|
| `put` | A function's address is stored in static data | The variable, the offset in it, and the function's number. It may come again for the same place, and then replaces what was there. |
| `variable` | A constant was computed that is a function's address | The variable that stands for the function wherever FTLC wants a variable and an offset. It is never written. |
| `number` | The way back | The function's number, or 0 if the variable is an ordinary one or null. |
| `dispatcher` | After the parse, for each type of function that is called through a pointer, except those of `std::function`. Asked in each round of `whole.finish` | `d` is the function that does these calls: give it a body. `key` is FTLC's text for the signature. `open`: any function may be called with it. `via_base`: members that come from a pointer to a base's member, with the bases on the way. True only if it changed something. |
| `call_variadic` | A call through a pointer to a function with `...` | The pointer, its function type and the arguments, none of them converted yet. Returns the call. |
| `next_argument` | `va_arg(ap, t)` | `step` is how far FTLC would move on. Returns the address of the argument, and has to advance `ap` itself. A `float` is read as a `double`; in C++ a class of more than 8 bytes is read through a pointer stored there. |
| `address` | The constant `id` of type `t` is turned into code | The instruction that gives the address. |
| `constant_load` | The optimizer moves code out of loops | True if this load gives the same value each time, and may also be done if the loop never reaches it. |
| `position` | The executable is written | The function's offset in the code, or -1 for a null pointer. Also asked for negative numbers that the plugin itself put into relocations. |

### `shared`

May all be left out.

| Hook | When | What it gets and returns |
|---|---|---|
| `declared` | A global variable is declared or defined, also a `static` one and FTLC's own. Not for static data members | The variable, the number of its namespace, whether it is `inline`, and whether an `extern` inside a function declares it (`local`). |
| `elsewhere` | At the end of the parse: the program uses a function with C linkage that it doesn't define, and FTLC's C library has one of that name | True: it isn't the library's, don't connect the two. |
| `address` | Code needs the address of global variable `id` | The instruction that gives it, or null for the usual one. |
| `live` | The writer of the executable looks for the global variables that are used | For each more that has to stay: set `live[i]` and add `i` to `work`. |
| `thread_local_call` | The machine code of a call is written | True if it wrote the code itself. The register arguments are not in their registers yet; the result has to be in `rax` (ARM64: `x0`). `stays_call` has to be true for such a call. |
| `stays_call` | A call at the end of a function could become a jump | True: it has to stay a call. Asked several times for one call, so the answer must always be the same. |
| `thread_object` | A function's `thread_local` object has been made, in C++ | What else the thread does then, as an expression, or null. |
| `plan` | macOS, before the file is laid out | Fill in the `MachImage`: what it is (a program, a library or a bundle) and its name, the system it is for (`platform`: macOS, or iOS with its simulator) and that one's `oldest` version, the libraries it needs, and `sections`. Needed when the topic is on. |
| `section` | macOS, for each global variable, if `plan` has given sections | The number of the section the variable stands in, from 1, or 0 for the place FTLC chooses. In a section the variables stand in their order, without gaps if their sizes are multiples of their alignment. One in `__TEXT` can't hold an address. Variables that are all zeros stay in `__bss`. |
| `fill` | macOS, when everything has its address and before the file is signed | The same `MachImage`, now with the addresses. Write into the file through `bytes(address)`, and add to `binds` what the loader has to fill in and to `exports` what others may use. Needed when the topic is on. |
| `fill_pe` | Windows, when everything has its address | Fill in the `PeImage`: whether it is a DLL, with its name and the address of its `DllMain`, what the loader has to fill in (`binds`), what others may use (`exports`), and the unwind tables (`unwind`). With `shared.frame_rows`, `frames` says where each function keeps what. Write into the file through `bytes(address)`. Needed when the topic is on. |

### `objects`

| Hook | When | What it gets and returns |
|---|---|---|
| `write` | In place of writing an executable. Turn the topic on only with `-c`: without it `path` is null | The machine code and data, the path of the file to write, and the N of `-ON`. |

### `object_link`

May be left out.

| Hook | When | What it gets and returns |
|---|---|---|
| `files` | Before anything is compiled, for every command that links | The options with the input files. False if they are all sources. True: it did the whole link, and `status` is the exit code. `forked(what, f)` runs `f` in a process of its own and returns its exit code. |

### `names`

These only tell the plugin what FTLC itself doesn't keep. Use them to build a name that is the same in every file.

| Hook | When | What it gets and returns |
|---|---|---|
| `type` | An enumeration is read, or a `typedef` outside classes and functions. `using X = T` isn't reported | The type, its name, and for an enumeration in a class that class. `alias`: it is a `typedef`. |
| `inline_member` | A member function declared `inline` in its class | The function. |
| `static_member` | A static data member is declared | The variable, its class and its name. It may come more than once. |
| `function_instance` | An instance of a function template is made, or declared as a specialization | The function, the template and the arguments, which can still be parameters of a template around it. |
| `variable_instance` | An instance of a variable template is used. Called at each use | The variable, the template and the arguments. |
| `constant_instance` | An instance of a variable template is used whose value is known. FTLC makes no variable for it | The template and the arguments. |
| `constant_object` | The address of the last of these is needed, so it becomes a variable after all | The variable. |
| `specialized` | An explicit specialization is read, or a member is defined outside its class: a function `f`, or a static member `v` of `cls` | `from` is the token where the declaration begins. If it is 0, `is_inline` says whether the specialization is inline. `cls` can be null for a function. The result counts only for a static member: true if this only declares it, and then the parser has to stand at the `;`. |
| `late_value` | An `extern` variable gets its definition, also if that is its first declaration | The variable. |
| `type_info` | FTLC makes the object that `typeid(t)` names. Not with `abi`, which has `type_id` for that | That variable, and the type. |

### `instantiation`

FTLC makes an instance when something uses it, so it skips most explicit instantiations. Another file may count on them.
`reading` is set by the plugin while it has FTLC read such a declaration.

| Hook | When | What it gets and returns |
|---|---|---|
| `declaration` | `template` begins the explicit instantiation of a function, a variable or a member, which FTLC would skip | The token after `template`. True: it is read, with its semicolon. |
| `function` | A function's declaration is read up to its parameters, whatever it is | The class, the name and the type. For a function that isn't a member, class and type are null, and `spec_td_` and `spec_args_` of the parser have the template and its arguments. True: it was an explicit instantiation (`reading`) and is done. |
| `instance` | The same for a member template with its arguments, also for an explicit specialization | True: as above. |
| `specialization` | A specialization of a member template with a body is read, and FTLC hasn't made the function yet | The template and the arguments, to make the function even if this file doesn't call it. |
| `asked` | An explicit instantiation names this function | The function, which FTLC makes next. |
| `asked_member` | An explicit instantiation of a class includes this member function, also an implicit one or one of a nested class. `asked` isn't called for these | False: leave it out. |

### `classes`

`overrider` is set by the plugin while it calls `Parser::build_dispatcher`. That then makes a function which adjusts `this` and calls this one
function, in place of a choice by the class's number.

| Hook | When | What it gets and returns |
|---|---|---|
| `store` | A constructor or destructor sets what the object says its class is | The class and the object. Returns the code for all such words in it. |
| `place` | Code has a pointer `p` to a part of type `from` and needs the whole object | How many bytes the class's word in this part is behind the beginning of the whole object. |
| `finish` | In each round of `whole.finish`, before it, also if the program has no such classes | Writes the tables, and the functions for virtual calls, `dynamic_cast`, `typeid` and `delete` that FTLC would fill with a choice by numbers. |

### `callables`

| Hook | When | What it gets and returns |
|---|---|---|
| `value` | An object of class `cls` is put in a `std::function` of type `fty` | What the `std::function` holds to know it, in place of the negative `number`. Odd numbers are those of objects that FTLC keeps on the heap. |
| `entry` | FTLC has written one of its two functions that choose by that value: `d` copies and destroys callables (`entry` 0) or calls them (1) | Its `body`, to put code in front for values that other files made. It comes again with a new body when callables were added. |

### `exceptions`

`alloc` may be left out.

| Hook | When | What it gets and returns |
|---|---|---|
| `alloc` | `throw` or `std::make_exception_ptr` needs memory for an object of type `t` | Code that sets `p` to it, or null for FTLC's way. |
| `number` | Code sets `exc_type_` or compares it | The value for the type with FTLC's number `id`. Not 0. |
| `may_raise` | At the end of the parse, for each function with a body in which FTLC sees no `throw` | False: it never comes back with an exception, and the checks after its calls are left out. |
| `current` | The end of the parse, just before `whole.finished` | Writes the function that tells the type of the exception being handled (`__ftl_exc_type_info`), and the one that gives the text for an exception that nobody catches (`HookId::lib_exc_current`), if the program uses them. |
| `finish` | FTLC has written its functions that compare and free exceptions by their numbers. Only if the program uses exceptions | Replaces the bodies of those that have to know types of other files. If `number` changes the numbers, `exc_isa_` has to be one of them: FTLC's compares its own. |

### `abi`

Meant to be used with `classes`.

| Hook | When | What it gets and returns |
|---|---|---|
| `place_virtual_bases` | A class has all its members and has virtual bases | Sets `offset` and `ptr_offset` of each in `sd->vbases`, the size and alignment without them (`nvsize`, `nvalign`), and `align`. `align_as` is that of an `alignas`, `empties` the end of its empty parts. Returns the size. |
| `primary_base` | A class with virtual functions has no polymorphic base except virtual ones | The virtual base whose table it shares, or null. |
| `new_slot` | `m` overrides `v` | True: `m` gets a slot of its own besides that of `v`, for instance because its result has to be adjusted. |
| `virtual_base` | Code needs the virtual base of an object | The base as an expression. |
| `pass_tables` | Before the call of a constructor or destructor for a base that has virtual bases itself | The base's type and its address. Returns code that tells the called function which tables to use. |
| `enter_tables` | The beginning of a constructor or destructor of a class with virtual bases | The object, and the variable `sub` that isn't 0 if it is a part of another. Returns code that takes what `pass_tables` left, or null. |
| `part` | A base is constructed or destroyed, and what was made may have to be destroyed if an exception follows | `p`, which will point to it, and the part itself. |
| `adjusted_this` | A function made for `Classes::overrider` passes `this` on, and the class has virtual bases | The address the overriding function wants, as a number. |
| `caught_base` | A handler for a pointer to a virtual base caught a pointer to a derived class | The pointer `p`. The lower half of `-1 - code` is the base's `ptr_offset`. Returns the base's address as a number; FTLC adds the upper half, the place in that base. With `library_exceptions` the result isn't used. |
| `type_id` | `typeid(t)` | The object, of type `as`: `std::type_info`. |
| `delete_object` | `delete p`, where the class has a virtual destructor. Not for `::delete` and `delete[]` | `usual` is FTLC's code for it. Returns the code to use; constant evaluation still needs `usual`. |
| `static_guard` | A static variable in a function is initialized at run time. Not for `thread_local` | `init` does it, `done` notes that it happened. Returns both, with what makes sure that only one file's code does it. |
| `labelled` | A function is declared with `asm("name")`, only in C++ | The function and that name. |

### `member_pointers`

| Hook | When | What it gets and returns |
|---|---|---|
| `inside` | FTLC wants to set an object to zero in one go | True if `t` has a pointer to a data member in it, whose null isn't 0. `new T[n]()` is an error for such a type. |
| `nulls` | An object is set to zero by the front end | Code that sets those in it to null, or null if it has none. |
| `set_null` | The same in the IR, after the bytes are set to zero | The address and type of the object. It may have no such pointers. |
| `put` | A pointer to a member function is stored in static data | The variable, the offset and the constant: the function's number, or 0. Such a pointer has 16 bytes. |
| `call` | `(obj.*pm)(...)` | `bound->a` is the object's address and `bound->b` the pointer of type `t`. Changes them to the `this` to pass and the function's address. `bound->b` is evaluated before `bound->a`. |
| `cast` | A pointer to a member function is converted to one of a base or a derived class, and `this` has to change for that | `delta` is what has to be added to `this`. Returns the converted pointer. |
| `load` | Code reads a pointer to a member from memory | The instruction with FTLC's form of the value. `tb` says what else may be at this address, `vol` is `volatile`. |
| `store` | Code writes one | `v` in FTLC's form, to be written in the plugin's. |

### `exact_words`

FTLC keeps a template's declaration only as far as it needs it. To get all of it, the plugin sets `on`, and `of` to the template, and calls
`Parser::build_pattern`, which reads the declaration once more with these hooks. Afterwards it sets both back.

| Hook | When | What it gets and returns |
|---|---|---|
| `lost` | Something is read that the result won't contain | Nothing. The plugin has to note that the declaration isn't exact. |
| `decltype_` | At `decltype(`, except `decltype(auto)` | Reads it, and returns a type that stands for it. |
| `array_size` | After the `[` of an array, unless it is `[]` | True: it read the size, up to the `]`, and `n` is a number that stands for it. |
| `argument` | At an argument of a template, unless the parameter is a template | True: it read the argument and added it to `args`. `type_param`: a type is expected. The parser then has to stand at the `,` or `>` behind it. |
| `auto_` | The declaration's type is `auto` or `decltype(auto)` | FTLC's type for it and its `const` and `volatile`. Returns a type that stands for the word. |
| `constraints` | The end of the declaration, while the parameters still have their names | The template, to read its constraints. |

### `library`

With `c_only` the C library is another one and the C++ library stays FTLC's: then `ordering_kind`, `ordering_in` and `ordering_out` give what
they get (for the first, FTLC's `Parser::ordering_kind`), and the rest of this paragraph is not needed. Otherwise:
FTLC takes a namespace called `std` as its own library's. So in `source.tokens` the plugin gives the program's `std` another word with the
same spelling, `interner().twin("std")`. When `opened` tells of the namespace with that word, the plugin
sets `std_ns` to its number. `opened` may be left out.

| Hook | When | What it gets and returns |
|---|---|---|
| `opened` | A namespace is opened at the top level for the first time | Its name and its number. |
| `unit` | Before a source file is preprocessed. With `-c` it can be asked twice for one file | Whether it is C++ and whether `-std=c++NN` was given (`strict`), not `gnu++NN`. It may change the directories for `#include` (null: those of the command line stay) and the `#define` lines in front of the file. |
| `predefined` | The preprocessor has FTLC's own macros, only for C++ | The preprocessor, to add and remove macros. |
| `unseen` | `#ifdef`, `#ifndef` or `defined` names a macro | `true` if it is not to be found there, although it is defined. |
| `header` | `#include`, `#include_next` or `__has_include` names a header that none of the directories has | Asked once for each of them, in their order, with the name as it is written. Returns another path where it may be, or an empty string. FTLC looks whether there is such a file, and takes the first. |
| `text` | A header is going to be read | The path of its file. Returns what is read instead, which has to stay in memory, or an empty text for the file itself. It may be asked several times for one file, so the answer must always be the same. |
| `builtin_function` | A builtin's name is called that the program didn't declare as a C function, and that FTLC doesn't handle itself | The name, without `__builtin_`. Returns the function to call, whose arguments FTLC reads, or null to go on as usual. |
| `owns` | A function is declared | What has the name already, or null: then return false. True: it belongs to FTLC's library, and the new function doesn't overload it. |
| `beside` | After that | The program's new function, and what had the name before. Returns the function to use. |
| `ordering_kind` | FTLC asks whether the result type of a defaulted `<=>` is one of `<compare>` | 0: `strong_ordering`, 1: `weak_ordering`, 2: `partial_ordering`, -1: none of them. |
| `ordering_in` | The program's own `operator<=>` gave `e` | The same value as FTLC's type. Any other `e`, also null, comes back as it is. |
| `ordering_out` | FTLC's `<=>` gave `e` | The same value as the library's class: the one of `as`, or if that is null the one that fits. Any other `e`, also null, comes back as it is. |

### `library_exceptions`

Meant to be used with `library` and `exceptions`. All return code.

| Hook | When | What it gets and returns |
|---|---|---|
| `thrown` | `throw x`: the object of type `t` at `p` is complete, and `exc_obj_` is set, but `exc_type_` isn't yet | Hands it to the library. |
| `rethrow` | `throw;`, and where FTLC itself passes on an exception that no handler took | Sets `exc_obj_` and `exc_type_` to the exception being handled. If there is none, the program has to end. |
| `begin_catch` | A handler begins | Tells the library. |
| `caught` | The handler gets its parameter, of type `base`, if that has a name | The address of what it caught, as a pointer to `base`. The plugin does the conversion to a base. |
| `end_catch` | The handler ends, also by another exception | Tells the library, which may free the exception. Asked once, for the function that all handlers share. |
| `hold` | FTLC keeps one more reference to the exception `obj` | Counts it. `obj` can be null when the program runs, as for the next two. |
| `release` | FTLC gives one up | Counts it, and frees the exception after the last. |
| `held` | `std::current_exception` | What an `exception_ptr` holds for `obj`. |
| `rethrow_held` | `std::rethrow_exception(held)` | Throws it. `pointer` is the type of `held`. |
| `bad_typeid` | `typeid(*p)`, where `p` is null | Throws `std::bad_typeid`. |
| `bad_cast` | `dynamic_cast` to a reference, where the object isn't of that class | Throws `std::bad_cast`. |

### `complex_types`

May all be left out.

| Hook | When | What it gets and returns |
|---|---|---|
| `is` | FTLC asks whether a type is complex, and it isn't one of its own | True if it is one of the plugin's. |
| `type` | The complex type with parts of type `part` is needed | The plugin's type, a `struct` with the real part first, or null for FTLC's. |
| `make` | A complex number is made of two parts | The number of type `t`, or null for FTLC's way. |
| `convert` | `e`, a real or complex number, is converted to the complex type `t` | The converted value, or null for FTLC's way. |
| `function` | FTLC calls a function of its runtime for complex, 128-bit or other numbers that the processor doesn't have | The name of the function to call instead, which has to be in FTLC's runtime too, or `""`. |

### `float128`

`own` is the type for `__float128`, which the plugin sets when it makes it.

| Hook | When | What it gets and returns |
|---|---|---|
| `type` | The program says `__float128`, only in C++ | The type, always the same one. It has the size and name of `_Float128`, by which FTLC's arithmetic goes, but a `StructDef` of its own. |
| `retyped` | After each operation of FTLC's on such a number | The call `e` that does it, and the type `t`. Returns `e` with the type `t` if it gives such a number; the `int` of a comparison or the `long` of a conversion comes back as it is. |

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
