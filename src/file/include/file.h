#ifndef PERSPECTA_FILE_H
#define PERSPECTA_FILE_H

#include <stdio.h>
#include "arena.h"
#include "error.h"
#include "types.h"

typedef struct {
    FILE *handle;
    const char *path;
    bool is_open;
}File;

Error File_open(File *self, const char *path, const char *mode);
Error File_close(File *self);

/* Reads the remaining bytes. Returned buffer is owned by `arena` and has a
 * trailing NUL byte (not counted in out_size). */
Error File_read_whole(File *self, Arena *arena, const u8 **out_bytes, usize *out_size);

#endif