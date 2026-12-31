#include "file.h"
#include "error.h"
#include "arena.h"
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

Error File_open(File *self, const char *path, const char *mode){
    if(self == NULL || path == NULL || mode == NULL) {
        return ERROR(ERR_INVALID_ARGUMENT, "invalide arguments");
    }

    //make sure is empty
    self->handle = NULL;
    self->path = NULL;
    self->is_open = false;

    FILE *h = fopen(path, mode);
    if(h == NULL) {
        int saved = errno;
        Error err = ERROR(ERR_FILE_OPEN, "could not open file");
        err.system_code = saved;
        return err;
    }

    self->handle = h;
    self->path = path;
    self->is_open = true;

    return  ERROR_OK;
}

Error File_close(File *self){
    if (self == NULL) {
        return ERROR(ERR_INVALID_ARGUMENT, "Invalid FIle");    
    }

    //already closed
    if(!self->is_open || self->handle == NULL){
        return ERROR_OK;
    }

    if (fclose(self->handle) != 0) {
        int saved_errno = errno;

        //even on failure, clear fields to avoid double-free/double-close
        self->handle = NULL;
        self->path=NULL;
        self->is_open=false;

        Error err = ERROR(ERR_FILE_CLOSE, "Could not close file");
        err.system_code = saved_errno;

        return err;
    }

    self->handle = NULL;
    self->path=NULL;
    self->is_open=false;

    return ERROR_OK;
}

Error File_read_whole(File *self, Arena *arena, const u8 **out_bytes, usize *out_size) {
    if (out_bytes != NULL) {
        *out_bytes = NULL;
    }
    if (out_size != NULL) {
        *out_size = 0;
    }
    if (self == NULL || arena == NULL || out_bytes == NULL || out_size == NULL) {
        return ERROR(ERR_INVALID_ARGUMENT, "invalid File_read_whole arguments");
    }
    if (!self->is_open || self->handle == NULL) {
        return ERROR(ERR_FILE_READ, "file is not open");
    }

    usize capacity = 4096;
    usize length = 0;
    u8 *buffer = (u8 *)arena_alloc(arena, capacity);
    if (buffer == NULL) {
        return ERROR(ERR_OUT_OF_MEMORY, "could not allocate file buffer");
    }

    for (;;) {
        if (length == capacity) {
            if (capacity > ((usize)-1) / 2 || capacity * 2 > ((usize)-1) - 1) {
                return ERROR(ERR_OUT_OF_MEMORY, "file is too large");
            }
            usize next_capacity = capacity * 2;
            u8 *next = (u8 *)arena_alloc(arena, next_capacity);
            if (next == NULL) {
                return ERROR(ERR_OUT_OF_MEMORY, "could not grow file buffer");
            }
            memcpy(next, buffer, length);
            buffer = next;
            capacity = next_capacity;
        }

        usize read = fread(buffer + length, 1, capacity - length, self->handle);
        length += read;
        if (read == 0) {
            if (ferror(self->handle)) {
                int saved_errno = errno;
                Error err = ERROR(ERR_FILE_READ, "could not read file");
                err.system_code = saved_errno;
                return err;
            }
            break; /* EOF */
        }
    }

    /* Guarantee a trailing NUL without affecting out_size. */
    if (length == capacity) {
        u8 *next = (u8 *)arena_alloc(arena, capacity + 1);
        if (next == NULL) {
            return ERROR(ERR_OUT_OF_MEMORY, "could not allocate NUL terminator");
        }
        memcpy(next, buffer, length);
        buffer = next;
    }
    buffer[length] = '\0';

    *out_bytes = buffer;
    *out_size = length;
    return ERROR_OK;
}