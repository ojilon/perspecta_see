# Changelog

## Unreleased

### Core foundation
- `Error` struct with `ERROR`/`ERROR_OK` macros, `error_print`; added
  `ERR_OUT_OF_MEMORY`, `ERR_PARSE`, `ERR_NOT_FOUND`.
- `File` handle: `File_open`, `File_close`, `File_read_whole` (arena-owned,
  NUL-terminated buffer, chunked reads with overflow checks).
- `Arena`: bump allocator with 16-byte alignment; owns every block it hands out.
- `String` (`strview`): borrowed view helpers (`string_from_cstr`,
  `string_from_range`, `string_slice`, `string_equals*`, `starts_with`,
  `ends_with`, `contains_char`, `string_copy_into`).
- `Vec`: arena-backed dynamic array used for all index collections.
- `path`: directory walker (`dir_open`/`dir_read`/`dir_close`, Windows and
  POSIX) and recursive `.c`/`.h` file collection, skipping build/VCS folders.
- `token`: C tokenizer (keywords, identifiers, numbers, strings/chars, comments,
  preprocessor lines with `\` continuation, multi-char punctuation, line/col).

### Indexer, renderer and CLI
- `index`: single-pass heuristic indexer for functions, prototypes, structs,
  enums, globals, macros and includes; scope variables with storage kind
  (`scalar`, `ptr`, `array`, `copy`) and read/write counts; call-site
  extraction with first-argument text; same-file-first call resolution and
  parameter binding notes.
- `render`: box-drawing ASCII structural maps, summary, focused region view
  (`[CURRENT]`/`[LINKED]`), call wiring with bundled `xN` counts and
  same-file/cross-file/external arrows, includes/macros section, token dump,
  JSON output.
- CLI (`src/main.c`): `scan`, `show`, `map`, `tokenize`, `demo`, `--help`,
  `--version`; flags `--region`, `--calls/--no-calls`, `--scopes/--no-scopes`,
  `--defs/--no-defs`, `--summary`, `--json`, `--map`, `--all`, `--output`.
- `demo`: self-test for strview, Vec, tokenizer and call linking plus the
  embedded `Array`/`expose`/`main` example map.
- `CMakeLists.txt` and updated `build.bat` build the module layout
  (`src/<module>/<module>.c`, headers in `src/<module>/include/`).
- `(No releases yet — first release is v0.1.0, see Phase 6)`
