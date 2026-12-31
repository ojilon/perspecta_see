# perspecta_see

ASCII structural maps for C codebases — pure C11, no dependencies beyond the
C standard library and CMake (or a plain `gcc` command).

`perspecta_see` scans a directory (or single `.c`/`.h` file), indexes
functions, prototypes, structs, enums, globals, macros and includes, links
call sites to definitions, and renders a region-based structural map with call
wiring, parameter-binding notes and scope summaries.

## Build

With CMake:

```sh
cmake -B build
cmake --build build
```

On Windows you can also run `build.bat` (uses `gcc` directly and writes
`perspecta.exe` in the repo root). The compiler flags include
`-std=c11 -Wall -Wextra -Wpedantic`.

## Usage

```sh
./build/perspecta scan src                 # full structural map of a tree
./build/perspecta scan src --summary       # per-file line/byte/entity counts
./build/perspecta show --region main --calls --scopes
./build/perspecta show --region File_open src/file/file.c
./build/perspecta scan src --json --output map.json
./build/perspecta tokenize src/main.c      # token stream dump
./build/perspecta demo                     # self-test + embedded example map
./build/perspecta --help
```

`scan`, `map` and `show` accept:

| Flag | Effect |
| ---- | ------ |
| `--region <name>` | Focus on one entity and its direct callers/callees |
| `--calls` / `--no-calls` | Show or hide call wiring |
| `--scopes` / `--no-scopes` | Show or hide scope details |
| `--defs` / `--no-defs` | Show or hide includes/macros |
| `--summary` | Print per-file summary instead of the map |
| `--json` | Emit JSON instead of ASCII |
| `--map` | Select the map view explicitly |
| `--all` | No default depth / wire / entity caps |
| `--output <file>` | Write output to a UTF-8 file |

With no `--region`, the map orders regions breadth-first from `main` (capped at
48 regions) followed by remaining entities by group/file/line. Focused
`--region` views show only the focused region and its direct neighbours.

## Module layout

Every module has its own folder and a self-contained header:

```text
src/
  main.c                     CLI entry point
  types/include/types.h      fixed-width aliases (u8, usize, ...)
  error/                     Error + ErrorCode
  file/                      File handle and whole-file read
  arena/                     bump allocator (owns all allocations)
  strview/                   String view helpers
  vec/                       arena-backed dynamic vector
  path/                      dir walk, path helpers, recursive file scan
  token/                     C tokenizer
  index/                     parser / indexer / call linker
  render/                    ASCII and JSON renderers
  demo/                      self-test and embedded example
```

Each module is `src/<module>/<module>.c` with `src/<module>/include/<module>.h`.
Both `CMakeLists.txt` and `build.bat` discover new module folders
automatically.

## Ownership model

- The `Index` and all of its collections (files, entities, scopes, calls) are
  allocated from one `Arena`. Callers create the arena, call
  `index_build`, and free the arena once at the end. Nothing in the index is
  individually freed.
- `Vec` storage is arena-owned, including blocks produced during growth.
- `File_read_whole` returns a NUL-terminated buffer owned by the arena passed
  in.
- `String` values are non-owning views into arena or file buffers; they must
  not outlive the arena they came from.

## Heuristic limits (deliberate)

This is a structural reader, not a compiler frontend:

- Macros are collected and listed, but never expanded.
- Calls are matched by name only; same-file definitions win. A name that is
  not a known struct/enum/macro and has no indexed definition is shown as
  external. Calls to macros defined in unindexed headers can therefore look
  like external functions, and Win32-style capitalized calls are treated as
  external.
- Struct/enum/type casts are recognized by known type names or by a
  capitalized/`_t` identifier shape; other typedefs are not resolved.
- Scope variables and parameters come from declaration shapes (`type name`,
  pointers, arrays, `{}` initializers), not from a full declaration parser.
  Nested or unnamed structs may produce duplicate or incomplete entities.
- No full preprocessor, no type checking, no control-flow graph.
- The CLI arena is a compile-time 16 MiB (`PERSPECTA_ARENA_BYTES` in
  `src/main.c`); it is not runtime-configurable yet.

Parked ideas live in `docs/ideas/BACKLOG.md`.

## Development

- `docs/guides/code-style.md` — naming, headers, includes, ownership
- `docs/guides/error-handling.md` — how errors flow through the code
- `docs/journey/` — one-year plan, session logs, and current state
