#include "arena.h"

#include <stdlib.h>
#include <string.h>

static usize align_up(usize value, usize align) {
    usize rem = value % align;
    return rem == 0 ? value : value + (align - rem);
}

Error arena_create(Arena *self, usize capacity) {
    if (self == NULL) {
        return ERROR(ERR_INVALID_ARGUMENT, "NULL Arena");
    }
    self->buffer = NULL;
    self->size = 0;
    self->used = 0;
    if (capacity == 0) {
        return ERROR_OK;
    }
    self->buffer = (u8 *)malloc(capacity);
    if (self->buffer == NULL) {
        return ERROR(ERR_OUT_OF_MEMORY, "could not allocate arena");
    }
    self->size = capacity;
    return ERROR_OK;
}

void *arena_alloc(Arena *self, usize size) {
    if (self == NULL || self->buffer == NULL || size == 0) {
        return NULL;
    }
    usize offset = align_up(self->used, ARENA_ALIGN);
    if (offset > self->size || size > self->size - offset) {
        return NULL;
    }
    void *result = self->buffer + offset;
    self->used = offset + size;
    return result;
}

void *arena_alloc_zeroed(Arena *self, usize size) {
    void *result = arena_alloc(self, size);
    if (result != NULL) {
        memset(result, 0, size);
    }
    return result;
}

void *arena_copy(Arena *self, const void *src, usize size) {
    void *result = arena_alloc(self, size);
    if (result != NULL && src != NULL) {
        memcpy(result, src, size);
    }
    return result;
}

void arena_reset(Arena *self) {
    if (self != NULL) {
        self->used = 0;
    }
}

void arena_free(Arena *self) {
    if (self == NULL) {
        return;
    }
    free(self->buffer);
    self->buffer = NULL;
    self->size = 0;
    self->used = 0;
}
