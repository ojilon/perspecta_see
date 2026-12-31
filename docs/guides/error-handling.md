# Error handling in perspecta_see

The project uses a small custom error system. The public API is in
`src/error/include/error.h` and the implementation is in `src/error/error.c`.

## The convention

A function that can fail returns an `Error` by value. The function detects the
problem and returns it; it does not print or exit. The caller decides whether
to recover, retry, or propagate. The top-level CLI reports the error and chooses
the exit status.

```c
Error err = File_open(&file, path, "rb");
if (!error_is_ok(&err)) {
    return err; /* propagate */
}
```

Results other than the error are delivered through pointers or caller-owned
structs. Write outputs only after the operation has succeeded when practical,
so a failed call does not leave a misleading partial result.

## Error values

`Error` has these fields:

```c
typedef struct {
    ErrorCode code;
    const char *message;
    int system_code;
    const char *file;
    int line;
} Error;
```

- `ERR_NONE` is zero, so `ERROR_OK` and `Error err = {0}` mean success.
- `ERROR(code, message)` fills `file` and `line` from `__FILE__` and `__LINE__`.
  This is the implementation location, not the source file being analyzed.
- `system_code` is optional. Use it for a real OS/`errno` cause; do not invent
  one for every failure.
- `message` should remain a string literal. An `Error` returned by value must
  not point into a local buffer that expires when the function returns.

Current codes include invalid arguments, file open/read/close, internal errors,
out of memory, parse errors, and not-found results. Add a code only when a real
call site needs it.

## Propagation and recovery

Propagate when the caller cannot do anything useful:

```c
Error err = index_add_file(&index, path);
if (!error_is_ok(&err)) return err;
```

Recover only for a specific, understood case. For example, an optional file
might legitimately be absent, but an allocation failure should not be treated
as an empty index:

```c
Error err = File_open(&file, optional_path, "rb");
if (!error_is_ok(&err) && err.code != ERR_FILE_OPEN) return err;
if (error_is_ok(&err)) {
    /* use the file, then close it */
}
```

Do not turn every `ERR_FILE_OPEN` into success: check whether absence is
actually the expected case for that caller.

## Cleanup

Acquire resources in small steps and release them on every path. A single
cleanup path is useful when several resources are involved:

```c
Error err = ERROR_OK;
File file = {0};

err = File_open(&file, path, "rb");
if (!error_is_ok(&err)) return err;

/* read or process the file */

Error close_err = File_close(&file);
if (error_is_ok(&err)) err = close_err;
return err;
```

Capture `errno` immediately after the failing operation, before another library
call can overwrite it. `File_close` clears the handle fields even when closing
fails, which prevents a second close from reusing the old handle.

## What is not current

A generic `Result<T>`-style API is only an idea, not an implemented second error
system. Do not copy old `FileInfo`, `Unpack_for_file_properties`, or generated
`version.h` examples into new code. Follow the actual module headers and the
current CLI in [../../README.md](../../README.md).

## Project rules

1. Return `Error`; check every result with `error_is_ok`.
2. Do not print deep errors or call `exit()` in modules.
3. Recover only from exact codes you understand.
4. Release acquired resources on all paths.
5. Capture `errno` immediately when it is available.
6. Keep messages literal and allocation-free in error paths.
7. Use named error codes and sentinels, not bare numeric failures.
8. Use `assert()` for programming bugs, not missing files or bad user input.
