#include "path.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#undef ERROR /* windows.h defines ERROR as 0; restore our error.h macro */
#define ERROR(code, message) error_make((code), (message), __FILE__, __LINE__)
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

static bool is_separator(char c) {
    return c == '/' || c == '\\';
}

Error path_join(Arena *arena, const char *a, const char *b, const char **out) {
    if (out != NULL) {
        *out = NULL;
    }
    if (arena == NULL || a == NULL || b == NULL || out == NULL) {
        return ERROR(ERR_INVALID_ARGUMENT, "invalid path_join arguments");
    }
    usize la = strlen(a);
    usize lb = strlen(b);
    if (la == 0) {
        *out = arena_copy(arena, b, lb + 1);
    } else if (lb == 0) {
        *out = arena_copy(arena, a, la + 1);
    } else {
        bool need_sep = !is_separator(a[la - 1]) && !is_separator(b[0]);
        usize size = la + (need_sep ? 1 : 0) + lb + 1;
        char *result = (char *)arena_alloc(arena, size);
        if (result == NULL) {
            return ERROR(ERR_OUT_OF_MEMORY, "could not allocate joined path");
        }
        memcpy(result, a, la);
        usize pos = la;
        if (need_sep) {
            result[pos++] = '/';
        }
        memcpy(result + pos, b, lb + 1);
        *out = result;
    }
    if (*out == NULL) {
        return ERROR(ERR_OUT_OF_MEMORY, "could not allocate joined path");
    }
    return ERROR_OK;
}

const char *path_base_name(const char *path) {
    if (path == NULL) {
        return "";
    }
    const char *base = path;
    for (const char *p = path; *p != '\0'; ++p) {
        if (is_separator(*p)) {
            base = p + 1;
        }
    }
    return base;
}

Error path_parent(Arena *arena, const char *path, const char **out) {
    if (out != NULL) {
        *out = NULL;
    }
    if (arena == NULL || path == NULL || out == NULL) {
        return ERROR(ERR_INVALID_ARGUMENT, "invalid path_parent arguments");
    }
    const char *end = path + strlen(path);
    while (end > path && is_separator(end[-1])) {
        --end;
    }
    while (end > path && !is_separator(end[-1])) {
        --end;
    }
    while (end > path && is_separator(end[-1])) {
        --end;
    }
    usize length = (usize)(end - path);
    char *result = (char *)arena_alloc(arena, length + 1);
    if (result == NULL) {
        return ERROR(ERR_OUT_OF_MEMORY, "could not allocate parent path");
    }
    if (length > 0) {
        memcpy(result, path, length);
    }
    result[length] = '\0';
    *out = result;
    return ERROR_OK;
}

bool path_is_c_source(const char *path) {
    String s = string_from_cstr(path);
    return string_ends_with_cstr(s, ".c") || string_ends_with_cstr(s, ".h");
}

#ifdef _WIN32

typedef struct {
    HANDLE handle;
    bool has_pending;
    WIN32_FIND_DATAA pending;
} WinDir;

Error dir_open(const char *path, void **out_handle) {
    if (out_handle != NULL) {
        *out_handle = NULL;
    }
    if (path == NULL || out_handle == NULL) {
        return ERROR(ERR_INVALID_ARGUMENT, "invalid dir_open arguments");
    }
    char pattern[PERSPECTA_MAX_PATH + 4];
    usize len = strlen(path);
    if (len >= PERSPECTA_MAX_PATH - 3) {
        return ERROR(ERR_INVALID_ARGUMENT, "directory path too long");
    }
    memcpy(pattern, path, len);
    if (len > 0 && !is_separator(path[len - 1]) && path[len - 1] != ':') {
        pattern[len++] = '\\';
    }
    pattern[len++] = '*';
    pattern[len] = '\0';

    WIN32_FIND_DATAA data;
    HANDLE handle = FindFirstFileA(pattern, &data);
    if (handle == INVALID_HANDLE_VALUE) {
        Error err = ERROR(ERR_FILE_OPEN, "could not open directory");
        err.system_code = (int)GetLastError(); /* Win32 error code, not errno */
        return err;
    }
    WinDir *state = (WinDir *)malloc(sizeof(*state));
    if (state == NULL) {
        FindClose(handle);
        return ERROR(ERR_OUT_OF_MEMORY, "could not allocate directory handle");
    }
    state->handle = handle;
    state->has_pending = true;
    state->pending = data;
    *out_handle = state;
    return ERROR_OK;
}

Error dir_read(void *raw, DirEntry *out) {
    if (raw == NULL || out == NULL) {
        return ERROR(ERR_INVALID_ARGUMENT, "invalid dir_read arguments");
    }
    WinDir *state = (WinDir *)raw;
    WIN32_FIND_DATAA data;
    if (state->has_pending) {
        data = state->pending;
        state->has_pending = false;
    } else {
        if (!FindNextFileA(state->handle, &data)) {
            out->name[0] = '\0';
            out->is_directory = false;
            return ERROR_OK;
        }
    }
    usize len = strlen(data.cFileName);
    if (len >= PERSPECTA_MAX_NAME) {
        len = PERSPECTA_MAX_NAME - 1;
    }
    memcpy(out->name, data.cFileName, len);
    out->name[len] = '\0';
    out->is_directory = (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    return ERROR_OK;
}

void dir_close(void *raw) {
    if (raw != NULL) {
        WinDir *state = (WinDir *)raw;
        FindClose(state->handle);
        free(state);
    }
}

#else

typedef struct {
    DIR *handle;
    char path[PERSPECTA_MAX_PATH];
} PosixDir;

Error dir_open(const char *path, void **out_handle) {
    if (out_handle != NULL) {
        *out_handle = NULL;
    }
    if (path == NULL || out_handle == NULL) {
        return ERROR(ERR_INVALID_ARGUMENT, "invalid dir_open arguments");
    }
    usize len = strlen(path);
    if (len >= PERSPECTA_MAX_PATH) {
        return ERROR(ERR_INVALID_ARGUMENT, "directory path too long");
    }
    DIR *handle = opendir(path);
    if (handle == NULL) {
        int saved = errno;
        Error err = ERROR(ERR_FILE_OPEN, "could not open directory");
        err.system_code = saved;
        return err;
    }
    PosixDir *state = (PosixDir *)malloc(sizeof(*state));
    if (state == NULL) {
        closedir(handle);
        return ERROR(ERR_OUT_OF_MEMORY, "could not allocate directory handle");
    }
    state->handle = handle;
    memcpy(state->path, path, len + 1);
    *out_handle = state;
    return ERROR_OK;
}

Error dir_read(void *raw, DirEntry *out) {
    if (raw == NULL || out == NULL) {
        return ERROR(ERR_INVALID_ARGUMENT, "invalid dir_read arguments");
    }
    PosixDir *state = (PosixDir *)raw;
    errno = 0;
    struct dirent *entry = readdir(state->handle);
    if (entry == NULL) {
        out->name[0] = '\0';
        out->is_directory = false;
        if (errno != 0) {
            int saved = errno;
            Error err = ERROR(ERR_FILE_READ, "could not read directory");
            err.system_code = saved;
            return err;
        }
        return ERROR_OK;
    }
    usize len = strlen(entry->d_name);
    if (len >= PERSPECTA_MAX_NAME) {
        len = PERSPECTA_MAX_NAME - 1;
    }
    memcpy(out->name, entry->d_name, len);
    out->name[len] = '\0';

    bool is_dir = false;
#ifdef DT_DIR
    if (entry->d_type == DT_DIR) {
        is_dir = true;
    } else if (entry->d_type == DT_UNKNOWN)
#endif
    {
        char full[PERSPECTA_MAX_PATH + 2];
        usize base_len = strlen(state->path);
        if (base_len < PERSPECTA_MAX_PATH) {
            memcpy(full, state->path, base_len);
            full[base_len] = '/';
            memcpy(full + base_len + 1, out->name, len + 1);
            struct stat st;
            if (stat(full, &st) == 0) {
                is_dir = S_ISDIR(st.st_mode);
            }
        }
    }
    out->is_directory = is_dir;
    return ERROR_OK;
}

void dir_close(void *raw) {
    if (raw != NULL) {
        PosixDir *state = (PosixDir *)raw;
        closedir(state->handle);
        free(state);
    }
}

#endif

static bool should_skip_dir(const char *name) {
    return strcmp(name, ".git") == 0 ||
           strcmp(name, "build") == 0 ||
           strcmp(name, "CMakeFiles") == 0 ||
           strcmp(name, ".tmp_concepts") == 0;
}

static int compare_paths(const void *a, const void *b) {
    const char *pa = *(const char *const *)a;
    const char *pb = *(const char *const *)b;
    return strcmp(pa, pb);
}

static Error collect_recursive(const char *root, Arena *arena, Vec *out_paths, int depth) {
    if (depth > 24) {
        return ERROR_OK; /* avoid symlink/reparse-point loops */
    }
    void *handle = NULL;
    Error err = dir_open(root, &handle);
    if (!error_is_ok(&err)) {
        return err;
    }
    for (;;) {
        DirEntry entry = {{0}, false};
        err = dir_read(handle, &entry);
        if (!error_is_ok(&err) || entry.name[0] == '\0') {
            break;
        }
        if (strcmp(entry.name, ".") == 0 || strcmp(entry.name, "..") == 0) {
            continue;
        }
        const char *full = NULL;
        err = path_join(arena, root, entry.name, &full);
        if (!error_is_ok(&err)) {
            break;
        }
        if (entry.is_directory) {
            if (should_skip_dir(entry.name)) {
                continue;
            }
            err = collect_recursive(full, arena, out_paths, depth + 1);
            if (!error_is_ok(&err)) {
                break;
            }
        } else if (path_is_c_source(full)) {
            err = vec_push(out_paths, &full, NULL);
            if (!error_is_ok(&err)) {
                break;
            }
        }
    }
    dir_close(handle);
    return err;
}

Error scan_collect_files(const char *root, Arena *arena, Vec *out_paths) {
    if (out_paths != NULL) {
        vec_clear(out_paths);
    }
    if (root == NULL || arena == NULL || out_paths == NULL) {
        return ERROR(ERR_INVALID_ARGUMENT, "invalid scan_collect_files arguments");
    }
    void *handle = NULL;
    Error err = dir_open(root, &handle);
    if (error_is_ok(&err)) {
        dir_close(handle);
        err = collect_recursive(root, arena, out_paths, 0);
        if (!error_is_ok(&err)) {
            return err;
        }
    } else {
        /* Not a directory: accept an existing single .c/.h file. */
        FILE *probe = fopen(root, "rb");
        if (probe == NULL) {
            Error open_err = ERROR(ERR_FILE_OPEN, "path is neither a directory nor a readable file");
            open_err.system_code = errno;
            return open_err;
        }
        fclose(probe);
        if (path_is_c_source(root)) {
            const char *copy = (const char *)arena_copy(arena, root, strlen(root) + 1);
            if (copy == NULL) {
                return ERROR(ERR_OUT_OF_MEMORY, "could not allocate path");
            }
            err = vec_push(out_paths, &copy, NULL);
            if (!error_is_ok(&err)) {
                return err;
            }
        }
    }
    if (out_paths->count > 1) {
        qsort(out_paths->data, out_paths->count, out_paths->elem_size, compare_paths);
    }
    return ERROR_OK;
}
