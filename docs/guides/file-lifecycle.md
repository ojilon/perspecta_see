# File handle lifecycle contract

The public API is declared in `src/file/include/file.h`.

## Initial state

`File f = {0};` is the normal closed starting state:

- `f.handle == NULL`
- `f.path == NULL`
- `f.is_open == false`

Initialize the object before passing it to `File_open`.

## Opening

```c
Error err = File_open(&f, path, "rb");
if (!error_is_ok(&err)) {
    /* handle the error */
}
```

On success, `f.handle` is open, `f.is_open` is true, and `f.path` borrows the
caller's `path` pointer. The pointer must remain valid while the file is open.

`File_open` currently resets the object fields before calling `fopen`. Calling
it on an already-open object therefore loses the old handle. This is a known
limitation: close the old file first, and do not use reopen-on-open as a
lifecycle pattern.

On a failed open, the object is left closed and an `Error` is returned. The
error can include the saved `errno` in `system_code`.

## Reading

`File_read_whole` reads the remaining bytes into an arena:

```c
Error err = File_read_whole(&f, &arena, &bytes, &size);
```

The returned `bytes` buffer is arena-owned and has a trailing NUL byte. `size`
is the number of source bytes and does not include that NUL. The arena must
outlive the buffer. Do not individually free the buffer.

## Closing

The caller that opened the file closes it on every path, including errors and
early returns:

```c
Error close_err = File_close(&f);
```

`File_close` on an already-closed object is a no-op returning `ERROR_OK`, so a
second close is safe. On a close failure, it clears the handle fields and
returns an error with the saved system cause; the old handle must not be used
again.
