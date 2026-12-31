> **Superseded historical note:** This log records the earlier structural-mapper stage. Its commands and next steps are not the current CLI contract. See the [current execution-flow session](2026-12-31-execution-flow-cli.md), [journey README](../README.md), and [project README](../../../README.md).

## Session metadata
- Date: 2026-12-31
- Phase: 2–6 (pulled forward to get a usable tool)
- Session: working structural mapper
- Time spent: long build session

## What I did
- Organized `src/` into `src/<module>/<module>.c` + `src/<module>/include/<module>.h`;
  added `CMakeLists.txt` and updated `build.bat` to discover modules.
- Added `arena`, `strview`, `vec`, `path`, `token`, `index`, `render` and `demo`
  modules on top of the existing `error` and `file` modules.
- Finished `File_read_whole` (arena-owned, NUL-terminated buffer).
- Built the CLI: `scan`, `show`, `map`, `tokenize`, `demo`, `--region`,
  `--calls`, `--scopes`, `--summary`, `--json`, `--all`, `--output`.
- Implemented heuristic indexing: functions, prototypes, structs, enums,
  globals, macros, includes, scopes (storage kind + read/write counts),
  call sites and same-file-first linking with binding notes.
- Implemented ASCII region maps, focused views, call wiring and JSON output.
- Dogfooded `perspecta scan src` and fixed real bugs: call wiring silently
  dropping wires (64 KiB local arena too small), macro body preview pointing
  at stack memory, brace-initializer comma splitting creating fake locals,
  duplicate focused wires, focused view pulling the whole BFS.

## What I learned
- A fixed 64 KiB scratch arena is easy to outgrow; check `vec_push` errors
  instead of throwing away results.
- Strings must either point into arena-backed data or be copied immediately;
  returning a slice of a stack buffer is a trap.
- `-Isrc` + a header named `string.h` shadows `<string.h>`; choose module names
  that do not collide with the C standard library.
- Windows headers define `ERROR` as 0, so `<windows.h>` users need
  `#undef ERROR` before the project macro.
- Renaming the arena default upward (16 MiB) plus error-checked pushes made
  full-tree scans reliable.

## What is next
- Add a `report` file-tree / include-graph view and a `check` diagnostics
  command using the scope and call data already collected.
- Tighten call resolution (known typedefs, macro-defined functions) and add
  tests for indexer edge cases.

## State
- [x] Compiles clean with CMake and `build.bat`
- [x] Visible result confirmed on screen (`scan src`, `show`, `--json`, `demo`)
- [ ] Session log committed
