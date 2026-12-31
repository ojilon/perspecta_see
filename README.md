# perspecta_see

`perspecta_see` is a pure-C11 command-line reader for C codebases. It is built
around a different question from a file tree: **what happens when I start at
`main` and follow the code?**

The tool indexes C and header files, then presents a small, moderated view of
source-order calls, branches, loops, returns, scopes, and argument/parameter
notes. It is a reading tool first, not a text editor. Text editing is not part
of the current scope.

The index is heuristic. It is useful for navigating and asking questions, but
it is not a compiler, preprocessor, type checker, or runtime tracer.

## Build

There are no dependencies beyond the C standard library and a C11 compiler.

With CMake:

```sh
cmake -S . -B build
cmake --build build
```

On Windows, `build.bat` discovers the module layout and writes
`perspecta.exe` in the repository root. On a Unix-like system, a direct build
also works without CMake:

```sh
mkdir -p build
cc -std=c11 -Wall -Wextra -Wpedantic -g \
  $(find src -name '*.c') \
  $(for d in src/*/include; do echo -n "-I$d "; done) \
  -o build/perspecta
```

The executable is named `perspecta` (or `perspecta.exe` on Windows).

## A short reading session

Start with a compact inventory, then follow one entry point. Do not start by
dumping the whole tree.

```sh
./build/perspecta scan src
./build/perspecta flow src --entry main --depth 2
./build/perspecta show main src --lines 24
./build/perspecta walk src
```

`flow` is a static call/reading tree. `walk` keeps a call stack and lets you
move one source-order step at a time. In `walk`, type `help` for commands:

```text
next / n                 advance one step
prev / p                 go back one step
into <step>              enter the call at that step
back / b                 return to the calling function
source [line]            show aligned source, optionally around a line
scope                    show parameters and locals
data                     show call/argument notes
callers                  show known callers
list [text]              list functions, optionally filtered
goto <name>              jump to a function by name
where                    show the current call stack
quit / q                 leave
```

## Commands

| Command | Purpose |
| --- | --- |
| `perspecta scan <path>` | Compact file/function inventory and reachable functions from the entry point. |
| `perspecta map <path>` | Alias for `scan`. |
| `perspecta flow <path>` | Depth-limited static call tree beginning at `main` or `--entry`. |
| `perspecta show <name> <path>` | Aligned source, scope, callers, and execution steps for one entity. |
| `perspecta show <path> --region <name>` | Equivalent focused form. |
| `perspecta walk <path>` | Interactive, one-step-at-a-time reading with a call stack. |
| `perspecta tokenize <file.c>` | Token stream with line and column information. |
| `perspecta demo` | Self-tests and a small embedded C example. |
| `perspecta --help` / `--version` | Usage and version. |

### Options

| Option | Effect |
| --- | --- |
| `--entry <name>` | Choose the starting function for `flow` and `walk` (default `main`). |
| `--depth <n>` | Limit call expansion in `flow` (default `2`). |
| `--limit <n>` | Limit steps shown per function in `flow` (default `6`). |
| `--lines <n>` | Limit source lines in `show` (default `24`). |
| `--region <name>` | Focus `show` on a function or other indexed entity. |
| `--source` | Include source excerpts in `flow`. |
| `--scope` / `--scopes` | Include parameter/local details in `flow`. |
| `--no-scopes` | Hide scope details in `flow`. |
| `--data` / `--no-data` | Show or hide argument/parameter and conversion notes. |
| `--calls` / `--no-calls` | Show or hide call/control steps. |
| `--all` | Explicitly lift display caps; use only when you want a larger dump. |
| `--summary` | Print a compact per-file line/byte summary. |
| `--json` | Emit the heuristic project index as JSON (schema 2). |
| `--output <file>` | Write the text report to a file instead of standard output. |

Older `--defs`, `--no-defs`, and `--map` options are accepted for compatibility;
the old box-drawing map is no longer the default view.

## What the views mean

A typical flow view keeps source-like lines and annotations instead of decorative
boxes:

```text
perspecta flow · src · entry: main · depth 2

main  main.c:...  (34 steps)
  int main(int argc, char **argv)
   1  L...  call    helper(value)   [value -> int value; by-value copy]
   2  L...  branch  if (ready)
   ... 28 more steps (walk to step through)
  -> helper  helper.c:...  (.. steps)
```

The important distinction is:

- **Source order** is the order in the function body, not a predicted runtime
  schedule.
- **Branches and loops** are possible paths to inspect, not proof that they run.
- **`->`** means a resolved call edge in the heuristic index.
- **`[conditional: ...]`** marks source inside an active `#if`/`#ifdef` region;
  the condition is not evaluated.
- **Data notes** describe the first-argument/first-parameter heuristic and
  storage shape. They are navigation hints, not a complete data-flow analysis.

Use `walk` when you need to inspect one call and its context without seeing the
whole graph.

## Module layout

```text
src/
  main.c                     CLI entry point
  types/include/types.h      fixed-width aliases (u8, usize, ...)
  error/                     Error and ErrorCode
  file/                      File handle and whole-file reads
  arena/                     bump allocator
  strview/                   borrowed String views
  vec/                       arena-backed dynamic vector
  path/                      directory walking and .c/.h collection
  token/                     C tokenizer
  index/                     heuristic parser, call linker, and FlowStep index
  render/                    moderated text, source, scope, and JSON views
  walk/                      interactive call-stack walkthrough
  demo/                      self-tests and embedded example
```

Each module normally has `src/<module>/<module>.c` and
`src/<module>/include/<module>.h`. CMake and `build.bat` discover that layout.

## Ownership and string rules

- `Index` collections and their backing storage belong to the caller-provided
  `Arena`; free the arena once when the index is no longer needed.
- `Vec` growth also uses arena storage. Do not individually free arena blocks.
- `File_read_whole` returns an arena-owned, NUL-terminated buffer. Its size does
  not include the trailing NUL.
- `String` is a pointer plus length and is **not necessarily NUL-terminated**.
  Use `%.*s` with the length, `print_str`-style bounded output, or
  `string_copy_into` when a C string is required. Never pass `String.data`
  directly to `%s` unless its termination is guaranteed.

## Deliberate heuristic limits

This is still a small static analyzer, not a complete C frontend:

- Calls are matched by name; definitions are preferred over prototypes, but
  function pointers, macros, and some cross-file cases remain unresolved.
- Macros are not expanded and preprocessor conditions are not evaluated.
- There is no full type system, control-flow graph, or runtime execution.
- Scope declarations and read/write counts are inferred from token shapes.
- The CLI currently uses a 16 MiB arena (`PERSPECTA_ARENA_BYTES` in `src/main.c`).

These limits are why the output labels views as static/heuristic instead of
claiming a complete runtime explanation.

## Development

- `docs/guides/studying-codebases.md` — a moderated reading workflow.
- `docs/guides/code-style.md` — C11 style, ownership, and safe string handling.
- `docs/guides/error-handling.md` — current error propagation conventions.
- `docs/journey/` — historical planning and session notes; see its README for
  the current state and superseded material.
