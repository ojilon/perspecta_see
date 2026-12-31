#ifndef PERSPECTA_ARENA_H
#define PERSPECTA_ARENA_H

#include "error.h"
#include "types.h"

/*
 * Arena owns its buffer. Caller frees the arena, never individual allocations.
 * All allocations are aligned to ARENA_ALIGN. Exhaustion returns NULL (not an
 * Error) so callers decide whether that means "out of memory" or "skip".
 */
#define ARENA_ALIGN 16u

typedef struct {
    u8 *buffer;
    usize size;
    usize used;
} Arena;

/* Allocates the backing buffer with malloc; caller must call arena_free. */
Error arena_create(Arena *self, usize capacity);
void *arena_alloc(Arena *self, usize size);
void *arena_alloc_zeroed(Arena *self, usize size);
void *arena_copy(Arena *self, const void *src, usize size);
void arena_reset(Arena *self);
void arena_free(Arena *self);

#endif
