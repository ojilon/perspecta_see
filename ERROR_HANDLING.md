# Error handling — current quick reference

The current implementation returns `Error` by value from operations that can
fail. The public declarations are in `src/error/include/error.h`; the
implementation is in `src/error/error.c`.

```c
Error err = File_open(&file, path, "rb");
if (!error_is_ok(&err)) {
    /* propagate, recover deliberately, or report at the top layer */
}
```

`Error` contains:

- `code`: an `ErrorCode` such as `ERR_INVALID_ARGUMENT`, `ERR_FILE_OPEN`,
  `ERR_OUT_OF_MEMORY`, `ERR_PARSE`, or `ERR_NOT_FOUND`.
- `message`: a string literal with a short explanation.
- `system_code`: an optional OS/`errno` value, or zero when there is no such
  cause.
- `file` and `line`: the implementation location filled by `ERROR`.

`ERROR_OK` and a zero-initialized `Error` mean success. `ERROR(code, message)`
captures `__FILE__` and `__LINE__`; those are not the input source location.

## Rules

1. Return errors; do not print them deep inside a module or call `exit()`.
2. Check every returned `Error` with `error_is_ok(&err)`.
3. Recover only from a specific code you understand; otherwise propagate it.
4. Release acquired files and other resources on every path, usually with one
   cleanup path.
5. Capture `errno` immediately after the failing operation.
6. Keep error messages as literals so a returned `Error` never depends on an
   expired stack buffer.
7. `main()` and the interactive top layer are the places that report errors and
   choose the process exit status.

The older `FileInfo`/`Unpack_for_file_properties` tutorial in this file was
replaced: it described an earlier prototype, not the current module layout.
See [docs/guides/error-handling.md](docs/guides/error-handling.md) for examples
and [README.md](README.md) for build and CLI commands.
