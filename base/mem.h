#ifndef BASE_MEM_H
#define BASE_MEM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "base/prefix.h"

typedef enum CBASE0_SYM(storage_kind) {
    CBASE0_STORAGE_RAW_BYTES = 0,
    CBASE0_STORAGE_ALLOCATED,
    CBASE0_STORAGE_TYPED_POOL,
} CBASE0_SYM(storage_kind);

typedef struct CBASE0_SYM(byte_span) {
    const unsigned char *data;
    size_t len;
} CBASE0_SYM(byte_span);

typedef struct CBASE0_SYM(mut_byte_span) {
    unsigned char *data;
    size_t len;
} CBASE0_SYM(mut_byte_span);

typedef struct CBASE0_SYM(text_span) {
    const char *data;
    size_t len;
} CBASE0_SYM(text_span);

/* Explicit storage backing descriptor; typed sub-allocations rely on caller alignment rules. */
typedef struct CBASE0_SYM(storage) {
    unsigned char *base;
    size_t size;
    size_t alignment;
    CBASE0_SYM(storage_kind) kind;
} CBASE0_SYM(storage);

CBASE0_API bool CBASE0_SYM(storage_init)(void *ptr, size_t size, size_t alignment, CBASE0_SYM(storage_kind) kind,
                                         CBASE0_SYM(storage) * out);

CBASE0_API bool CBASE0_SYM(storage_slice)(CBASE0_SYM(storage) storage, size_t offset, size_t count, size_t elem_size,
                                          size_t elem_align, void **out_ptr);

CBASE0_API void CBASE0_SYM(zero)(void *dst, size_t len);
CBASE0_API void CBASE0_SYM(fill)(void *dst, unsigned char byte, size_t len);
CBASE0_API void CBASE0_SYM(copy)(void *dst, const void *src, size_t len);
CBASE0_API void CBASE0_SYM(move)(void *dst, const void *src, size_t len);
CBASE0_API bool CBASE0_SYM(equal)(const void *a, const void *b, size_t len);
CBASE0_API size_t CBASE0_SYM(cstr_len)(const char *str, size_t max_len);
CBASE0_API uint64_t CBASE0_SYM(hash64_bytes)(uint64_t seed, const unsigned char *data, size_t len);
CBASE0_API uint32_t CBASE0_SYM(float_to_bits)(float value);
CBASE0_API float CBASE0_SYM(bits_to_float)(uint32_t bits);

#endif
