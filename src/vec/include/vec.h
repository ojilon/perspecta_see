#ifndef PERSPECTA_VEC_H
#define PERSPECTA_VEC_H

#include "arena.h"
#include "error.h"
#include "types.h"

/*
 * Arena-backed growable byte vector of fixed-size elements.
 * Vec does not own its backing memory: the Arena owns all blocks (including
 * superseded ones from growth). Caller frees the Arena, never Vec::data.
 * Vec::arena is borrowed and must outlive the Vec.
 */
typedef struct {
    u8 *data;
    usize count;
    usize capacity;
    usize elem_size;
    Arena *arena;
} Vec;

Error vec_init(Vec *self, Arena *arena, usize elem_size, usize initial_capacity);
Error vec_push(Vec *self, const void *elem, void **out_slot);
Error vec_add(Vec *self, void **out_slot); /* appends a zeroed slot */
void *vec_at(Vec *self, usize index);
const void *vec_at_const(const Vec *self, usize index);
void vec_pop(Vec *self);
void vec_clear(Vec *self);

#define VEC_AT(vec, T, index) ((T *)vec_at((vec), (index)))
#define VEC_AT_CONST(vec, T, index) ((const T *)vec_at_const((vec), (index)))
#define VEC_COUNT(vec) ((vec).count)

#endif
