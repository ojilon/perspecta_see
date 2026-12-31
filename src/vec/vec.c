#include "vec.h"

#include <string.h>

Error vec_init(Vec *self, Arena *arena, usize elem_size, usize initial_capacity) {
    if (self == NULL || arena == NULL || elem_size == 0) {
        return ERROR(ERR_INVALID_ARGUMENT, "invalid Vec arguments");
    }
    self->data = NULL;
    self->count = 0;
    self->capacity = 0;
    self->elem_size = elem_size;
    self->arena = arena;
    if (initial_capacity == 0) {
        return ERROR_OK;
    }
    if (initial_capacity > ((usize)-1) / elem_size) {
        return ERROR(ERR_OUT_OF_MEMORY, "Vec capacity overflow");
    }
    self->data = (u8 *)arena_alloc_zeroed(arena, initial_capacity * elem_size);
    if (self->data == NULL) {
        return ERROR(ERR_OUT_OF_MEMORY, "could not allocate Vec storage");
    }
    self->capacity = initial_capacity;
    return ERROR_OK;
}

static Error vec_grow(Vec *self, usize needed) {
    usize capacity = self->capacity == 0 ? 8 : self->capacity;
    while (capacity < needed) {
        if (capacity > ((usize)-1) / 2) {
            return ERROR(ERR_OUT_OF_MEMORY, "Vec capacity overflow");
        }
        capacity *= 2;
    }
    if (capacity > ((usize)-1) / self->elem_size) {
        return ERROR(ERR_OUT_OF_MEMORY, "Vec allocation overflow");
    }
    u8 *next = (u8 *)arena_alloc_zeroed(self->arena, capacity * self->elem_size);
    if (next == NULL) {
        return ERROR(ERR_OUT_OF_MEMORY, "could not grow Vec");
    }
    if (self->count > 0 && self->data != NULL) {
        memcpy(next, self->data, self->count * self->elem_size);
    }
    self->data = next;
    self->capacity = capacity;
    return ERROR_OK;
}

Error vec_push(Vec *self, const void *elem, void **out_slot) {
    if (self == NULL || elem == NULL) {
        return ERROR(ERR_INVALID_ARGUMENT, "invalid Vec arguments");
    }
    if (self->count == self->capacity) {
        Error err = vec_grow(self, self->count + 1);
        if (!error_is_ok(&err)) {
            return err;
        }
    }
    u8 *slot = self->data + self->count * self->elem_size;
    memcpy(slot, elem, self->elem_size);
    self->count++;
    if (out_slot != NULL) {
        *out_slot = slot;
    }
    return ERROR_OK;
}

Error vec_add(Vec *self, void **out_slot) {
    if (self == NULL) {
        return ERROR(ERR_INVALID_ARGUMENT, "NULL Vec");
    }
    if (self->count == self->capacity) {
        Error err = vec_grow(self, self->count + 1);
        if (!error_is_ok(&err)) {
            return err;
        }
    }
    void *slot = self->data + self->count * self->elem_size;
    self->count++;
    if (out_slot != NULL) {
        *out_slot = slot;
    }
    return ERROR_OK;
}

void *vec_at(Vec *self, usize index) {
    if (self == NULL || index >= self->count || self->data == NULL) {
        return NULL;
    }
    return self->data + index * self->elem_size;
}

const void *vec_at_const(const Vec *self, usize index) {
    if (self == NULL || index >= self->count || self->data == NULL) {
        return NULL;
    }
    return self->data + index * self->elem_size;
}

void vec_pop(Vec *self) {
    if (self != NULL && self->count > 0) {
        self->count--;
    }
}

void vec_clear(Vec *self) {
    if (self != NULL) {
        self->count = 0;
    }
}
