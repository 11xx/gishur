#ifndef BASE_ARENA_H
#define BASE_ARENA_H

#include <stdbool.h>
#include <stddef.h>

#include "base/mem.h"
#include "base/prefix.h"

typedef struct CBASE0_SYM(arena) {
    unsigned char *base;
    size_t capacity;
    size_t offset;
    size_t high_water;
    size_t base_align;
    CBASE0_SYM(storage_kind) storage_kind;
} CBASE0_SYM(arena);

typedef struct CBASE0_SYM(arena_mark) {
    size_t offset;
} CBASE0_SYM(arena_mark);

CBASE0_API bool CBASE0_SYM(arena_init)(CBASE0_SYM(storage) storage, CBASE0_SYM(arena) * out);
CBASE0_API void CBASE0_SYM(arena_reset)(CBASE0_SYM(arena) * arena);
CBASE0_API CBASE0_SYM(arena_mark) CBASE0_SYM(arena_save)(const CBASE0_SYM(arena) * arena);
CBASE0_API bool CBASE0_SYM(arena_rewind)(CBASE0_SYM(arena) * arena, CBASE0_SYM(arena_mark) mark);
CBASE0_API void *CBASE0_SYM(arena_alloc)(CBASE0_SYM(arena) * arena, size_t size, size_t alignment);
CBASE0_API void *CBASE0_SYM(arena_alloc_zero)(CBASE0_SYM(arena) * arena, size_t size, size_t alignment);
CBASE0_API void *CBASE0_SYM(arena_alloc_array)(CBASE0_SYM(arena) * arena, size_t count, size_t elem_size,
                                               size_t elem_align);
CBASE0_API size_t CBASE0_SYM(arena_used)(const CBASE0_SYM(arena) * arena);
CBASE0_API size_t CBASE0_SYM(arena_remaining)(const CBASE0_SYM(arena) * arena);
CBASE0_API size_t CBASE0_SYM(arena_high_water)(const CBASE0_SYM(arena) * arena);

#endif
