#ifndef BASE_UTF8_H
#define BASE_UTF8_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "base/prefix.h"

typedef enum CBASE0_SYM(utf8_status) {
    CBASE0_UTF8_OK = 0,
    CBASE0_UTF8_EOF,
    CBASE0_UTF8_INVALID_LEAD,
    CBASE0_UTF8_TRUNCATED,
    CBASE0_UTF8_INVALID_CONT,
    CBASE0_UTF8_OVERLONG,
    CBASE0_UTF8_SURROGATE,
    CBASE0_UTF8_OUT_OF_RANGE,
} CBASE0_SYM(utf8_status);

typedef struct CBASE0_SYM(utf8_decoded) {
    uint32_t codepoint;
    uint32_t byte_len;
    CBASE0_SYM(utf8_status) status;
} CBASE0_SYM(utf8_decoded);

CBASE0_API CBASE0_SYM(utf8_decoded) CBASE0_SYM(utf8_decode)(const char *data, size_t len, size_t offset);
CBASE0_API bool CBASE0_SYM(utf8_validate)(const char *data, size_t len);
CBASE0_API CBASE0_SYM(utf8_status) CBASE0_SYM(utf8_validate_ex)(const char *data, size_t len, size_t *out_offset);
CBASE0_API bool CBASE0_SYM(utf8_count)(const char *data, size_t len, size_t *out_count);

#endif
