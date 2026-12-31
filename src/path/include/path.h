#ifndef PERSPECTA_PATH_H
#define PERSPECTA_PATH_H

#include "arena.h"
#include "error.h"
#include "strview.h"
#include "types.h"
#include "vec.h"
#include <stdbool.h>

#define PERSPECTA_MAX_PATH 1024
#define PERSPECTA_MAX_NAME 260

typedef struct {
    char name[PERSPECTA_MAX_NAME];
    bool is_directory;
} DirEntry;

/* Platform-specific directory enumeration, isolated behind one interface.
 * dir_read returns ERROR_OK with out->name[0] == '\0' at end of directory. */
Error dir_open(const char *path, void **out_handle);
Error dir_read(void *handle, DirEntry *out);
void dir_close(void *handle);

/* Path helpers. All returned strings are NUL-terminated and arena-owned. */
Error path_join(Arena *arena, const char *a, const char *b, const char **out);
const char *path_base_name(const char *path);
Error path_parent(Arena *arena, const char *path, const char **out);
bool path_is_c_source(const char *path);

/* Recursively collects .c/.h paths under `root` (or just `root` if it is a
 * file). `out_paths` is a Vec of `const char *` allocated from `arena`. */
Error scan_collect_files(const char *root, Arena *arena, Vec *out_paths);

#endif
