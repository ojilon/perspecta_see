# Code style for perspecta_see

This is a small, beginner-friendly C11 project. Prefer readable code and explicit
ownership over cleverness. Consistency matters more than changing every name.

## Naming

| Thing | Style | Examples |
| --- | --- | --- |
| Types | `PascalCase` | `Error`, `File`, `String`, `Arena`, `Token` |
| Free functions | lower `snake_case`, usually with a module prefix | `index_add_file`, `render_flow`, `string_equals`, `vec_init` |
| Type-associated legacy APIs | `Type_operation` | `File_open`, `File_close` |
| Variables / fields | `snake_case` | `file_path`, `out_bytes`, `is_open` |
| Macros | `SCREAMING_SNAKE` | `ERROR`, `ERROR_OK`, `STRING_LITERAL` |
| Error codes | `ERR_` prefix | `ERR_FILE_OPEN`, `ERR_INVALID_ARGUMENT` |
| Header guards | `PERSPECTA_<FILE>_H` | `PERSPECTA_FILE_H` |

Do not mass-rename working APIs just to make the naming perfectly uniform.
New free functions should use the lower-case module-prefix style. The existing
`File_open`/`File_close` names are retained for compatibility.

## Module layout

Each module has an implementation and a public header:

```text
src/
  main.c                     CLI entry point
  arena/arena.c
  arena/include/arena.h
  file/file.c
  file/include/file.h
  walk/walk.c
  walk/include/walk.h
```

Headers are included by bare name (`#include "arena.h"`); the build adds every
`src/*/include` directory to the include path. `src/types/include/types.h` is
the shared base header for fixed-width aliases. One module owns one concern;
expose a function in its header instead of reaching into another module's
internals. Do not name a module after a C standard header such as `string.h`;
the string-view module is `strview`.

## Header and include rules

Every project header uses a guard:

```c
#ifndef PERSPECTA_ERROR_H
#define PERSPECTA_ERROR_H

/* declarations */

#endif
```

In a `.c` file, put its own header first, then project headers, then system
headers:

```c
#include "file.h"
#include "error.h"

#include <errno.h>
#include <stdio.h>
```

Project headers use quotes; system headers use angle brackets. Never include a
`.c` file.

## Const and output parameters

- Input pointers that are not modified are `const`.
- Outputs use non-const pointers, often with an `out_` name.
- `Error` is returned by value; results that are not the error go through
  pointers or caller-owned structs.

```c
bool string_equals(String a, String b);
Error File_read_whole(File *self, Arena *arena,
                      const u8 **out_bytes, usize *out_size);
```

## Ownership rules

1. State who allocates and who frees each resource.
2. The caller frees an `Arena`; never individually free its blocks.
3. `Vec` backing blocks belong to the same arena.
4. `File` owns its open handle. Close it exactly once after a successful open,
   including error and early-return paths.
5. Functions that need memory take an `Arena *` or a caller-provided buffer.
   Allocation in `arena_create` itself is documented and named explicitly.
6. Do not hide allocation in a getter or make a returned pointer depend on a
   local stack buffer.

## Strings are views, not C strings

`String` contains `data` and `length`. Its bytes are not necessarily followed by
`a NUL`.

Use one of these instead of `%s` on `String.data`:

```c
fprintf(out, "%.*s", (int)s.length, s.data);

char name[64];
(void)string_copy_into(s, name, sizeof(name));
fprintf(out, "%s", name);
```

Check the length before casting it to `int` when accepting untrusted input.
This rule applies to entity names, token text, paths stored as `String`, and
any future renderer.

## Errors and sentinels

Follow [error-handling.md](error-handling.md). Return `Error` from operations
that can fail and check it with `error_is_ok`.

Use named sentinels such as `PERSPECTA_NO_INDEX` for invalid indices and a
named line sentinel for invalid source lines. Do not use bare `-1` as an error
code. Use `ErrorCode` for failures.

## Output and navigation style

- Keep the project pure CLI for now; do not add a file-tree UI or text editing.
- Prefer aligned source and short text annotations over decorative boxes.
- Bound default lists and explain when more items exist.
- Show source line numbers and call locations so a reader can verify a claim.
- Label heuristic or static information instead of presenting it as a runtime
  guarantee.

## What to avoid

- Unchecked `strcpy`/`strcat` or unbounded formatting.
- Returning a `String` or pointer into a local array.
- Ignoring a returned `Error` without a written reason.
- Global error variables and `assert()` for ordinary runtime failures.
- Dumping an entire interconnected codebase when a focused view would do.
