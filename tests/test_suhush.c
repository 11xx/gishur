#include "suhush/suhush.h"

#include <stdalign.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                            \
            exit(1);                                                                                                   \
        }                                                                                                              \
    } while (0)

static void test_checked_arithmetic(void) {
    size_t out = 123U;
    CHECK(gishur_base_is_pow2(1U));
    CHECK(gishur_base_is_pow2(2U));
    CHECK(gishur_base_is_pow2(64U));
    CHECK(!gishur_base_is_pow2(0U));
    CHECK(!gishur_base_is_pow2(3U));
    CHECK(!gishur_base_is_pow2(12U));

    CHECK(gishur_base_size_add(10U, 20U, &out) && out == 30U);
    out = 77U;
    CHECK(!gishur_base_size_add(SIZE_MAX, 1U, &out) && out == 77U);
    CHECK(!gishur_base_size_add(SIZE_MAX - 5U, 6U, &out) && out == 77U);
    CHECK(gishur_base_size_add(SIZE_MAX - 5U, 5U, &out) && out == SIZE_MAX);

    CHECK(gishur_base_size_sub(30U, 12U, &out) && out == 18U);
    out = 99U;
    CHECK(!gishur_base_size_sub(5U, 6U, &out) && out == 99U);

    CHECK(gishur_base_size_mul(0U, SIZE_MAX, &out) && out == 0U);
    CHECK(gishur_base_size_mul(SIZE_MAX, 0U, &out) && out == 0U);
    CHECK(gishur_base_size_mul(100U, 200U, &out) && out == 20000U);
    out = 42U;
    CHECK(!gishur_base_size_mul(SIZE_MAX, 2U, &out) && out == 42U);
    CHECK(!gishur_base_size_mul((SIZE_MAX / 2U) + 1U, 2U, &out) && out == 42U);

    CHECK(gishur_base_align_up(0U, 16U, &out) && out == 0U);
    CHECK(gishur_base_align_up(1U, 16U, &out) && out == 16U);
    CHECK(gishur_base_align_up(16U, 16U, &out) && out == 16U);
    CHECK(gishur_base_align_up(17U, 16U, &out) && out == 32U);
    out = 55U;
    CHECK(!gishur_base_align_up(10U, 0U, &out) && out == 55U);
    CHECK(!gishur_base_align_up(10U, 3U, &out) && out == 55U);
    CHECK(!gishur_base_align_up(SIZE_MAX, 16U, &out) && out == 55U);
    CHECK(!gishur_base_align_up(SIZE_MAX - 7U, 16U, &out) && out == 55U);

    uint32_t u32 = 11U;
    CHECK(gishur_base_u32_add(100U, 250U, &u32) && u32 == 350U);
    CHECK(!gishur_base_u32_add(UINT32_MAX, 1U, &u32) && u32 == 350U);
    CHECK(gishur_base_u32_mul(40000U, 40000U, &u32) && u32 == 1600000000U);
    CHECK(!gishur_base_u32_mul(100000U, 100000U, &u32) && u32 == 1600000000U);

    CHECK(gishur_base_size_to_u32(UINT32_MAX, &u32) && u32 == UINT32_MAX);
#if SIZE_MAX > UINT32_MAX
    u32 = 88U;
    CHECK(!gishur_base_size_to_u32((size_t)UINT32_MAX + 1U, &u32) && u32 == 88U);
#endif

    CHECK(gishur_base_clz32(0U) == 32U);
    CHECK(gishur_base_clz32(1U) == 31U);
    CHECK(gishur_base_clz32(UINT32_C(0x80000000)) == 0U);
    CHECK(gishur_base_clz32(UINT32_C(0x00100000)) == 11U);
    CHECK(gishur_base_ctz32(0U) == 32U);
    CHECK(gishur_base_ctz32(1U) == 0U);
    CHECK(gishur_base_ctz32(UINT32_C(0x80000000)) == 31U);
    CHECK(gishur_base_ctz32(UINT32_C(0x00100000)) == 20U);
}

static void test_memory_and_storage(void) {
    unsigned char buf[16];
    gishur_base_fill(buf, 0xAAU, sizeof buf);
    for (size_t i = 0U; i < sizeof buf; i++) {
        CHECK(buf[i] == 0xAAU);
    }

    gishur_base_zero(buf, sizeof buf);
    for (size_t i = 0U; i < sizeof buf; i++) {
        CHECK(buf[i] == 0U);
    }

    gishur_base_zero(NULL, 0U);
    gishur_base_copy(NULL, NULL, 0U);
    gishur_base_move(NULL, NULL, 0U);
    CHECK(gishur_base_equal(NULL, NULL, 0U));
    CHECK(!gishur_base_equal(NULL, buf, 1U));

    unsigned char seq[8] = {1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U};
    gishur_base_copy(buf, seq, sizeof seq);
    CHECK(gishur_base_equal(buf, seq, sizeof seq));

    gishur_base_move(buf + 2, buf, 6U);
    unsigned char expect_fwd[8] = {1U, 2U, 1U, 2U, 3U, 4U, 5U, 6U};
    CHECK(gishur_base_equal(buf, expect_fwd, 8U));

    gishur_base_move(buf, buf + 2, 6U);
    CHECK(gishur_base_equal(buf, seq, 6U));

    CHECK(gishur_base_cstr_len("hello", 16U) == 5U);
    CHECK(gishur_base_cstr_len("hello", 3U) == 3U);
    CHECK(gishur_base_cstr_len(NULL, 16U) == 0U);

    uint32_t neg_zero = gishur_base_float_to_bits(-0.0f);
    uint32_t pos_zero = gishur_base_float_to_bits(0.0f);
    CHECK(neg_zero != pos_zero);
    CHECK(gishur_base_float_to_bits(gishur_base_bits_to_float(UINT32_C(0x3F800000))) == UINT32_C(0x3F800000));

    _Alignas(16) unsigned char raw[64];
    gishur_base_storage storage = {0};
    CHECK(!gishur_base_storage_init(NULL, 16U, 8U, SUHUSH_STORAGE_RAW_BYTES, &storage));
    CHECK(!gishur_base_storage_init(raw, sizeof raw, 3U, SUHUSH_STORAGE_RAW_BYTES, &storage));
    CHECK(!gishur_base_storage_init(raw + 1, sizeof raw - 1U, 16U, SUHUSH_STORAGE_RAW_BYTES, &storage));
    CHECK(gishur_base_storage_init(raw, sizeof raw, 16U, SUHUSH_STORAGE_RAW_BYTES, &storage));

    void *slice = NULL;
    CHECK(gishur_base_storage_slice(storage, 16U, 4U, sizeof(uint64_t), alignof(uint64_t), &slice));
    CHECK(slice == raw + 16);
    CHECK(!gishur_base_storage_slice(storage, 1U, 2U, sizeof(uint64_t), alignof(uint64_t), &slice));
    CHECK(!gishur_base_storage_slice(storage, 48U, 4U, sizeof(uint64_t), alignof(uint64_t), &slice));
    CHECK(!gishur_base_storage_slice(storage, 0U, SIZE_MAX, 8U, 8U, &slice));
}

static void test_arena(void) {
    _Alignas(32) unsigned char backing[128];
    gishur_base_storage storage = {0};
    CHECK(gishur_base_storage_init(backing, sizeof backing, 32U, SUHUSH_STORAGE_RAW_BYTES, &storage));

    gishur_base_arena arena = {0};
    CHECK(gishur_base_arena_init(storage, &arena));
    CHECK(gishur_base_arena_used(&arena) == 0U);
    CHECK(gishur_base_arena_remaining(&arena) == 128U);

    unsigned char *p1 = (unsigned char *)gishur_base_arena_alloc(&arena, 1U, 1U);
    CHECK(p1 != NULL);
    CHECK(gishur_base_arena_used(&arena) == 1U);

    gishur_base_arena_mark mark = gishur_base_arena_save(&arena);
    void *p2 = gishur_base_arena_alloc_zero(&arena, 16U, 16U);
    CHECK(p2 != NULL);
    CHECK(((uintptr_t)p2 & 15U) == 0U);
    CHECK(gishur_base_arena_used(&arena) == 32U);

    uint32_t *arr = (uint32_t *)gishur_base_arena_alloc_array(&arena, 16U, sizeof(uint32_t), alignof(uint32_t));
    CHECK(arr != NULL);
    for (size_t i = 0U; i < 16U; i++) {
        CHECK(arr[i] == 0U);
    }
    CHECK(gishur_base_arena_used(&arena) == 96U);
    CHECK(gishur_base_arena_high_water(&arena) == 96U);

    CHECK(gishur_base_arena_alloc(&arena, 64U, 8U) == NULL);
    CHECK(gishur_base_arena_alloc(&arena, 8U, 0U) == NULL);
    CHECK(gishur_base_arena_alloc(&arena, 8U, 3U) == NULL);
    CHECK(gishur_base_arena_alloc_array(&arena, SIZE_MAX, 4U, 4U) == NULL);
    CHECK(gishur_base_arena_used(&arena) == 96U);

    gishur_base_arena_mark bad_mark = {.offset = 100U};
    CHECK(!gishur_base_arena_rewind(&arena, bad_mark));
    CHECK(gishur_base_arena_rewind(&arena, mark));
    CHECK(gishur_base_arena_used(&arena) == 1U);
    CHECK(gishur_base_arena_high_water(&arena) == 96U);

    gishur_base_arena_reset(&arena);
    CHECK(gishur_base_arena_used(&arena) == 0U);
    CHECK(gishur_base_arena_remaining(&arena) == 128U);
}

static void test_utf8_valid(void) {
    CHECK(gishur_base_utf8_validate("", 0U));
    CHECK(gishur_base_utf8_validate(NULL, 0U));

    const char *sample = "A\xC3\xA9\xE4\xB8\xAD\xE6\x96\x87\xF0\x9F\x9A\x80";
    size_t sample_len = 1U + 2U + 3U + 3U + 4U;
    CHECK(gishur_base_utf8_validate(sample, sample_len));

    size_t count = 0U;
    CHECK(gishur_base_utf8_count(sample, sample_len, &count));
    CHECK(count == 5U);

    uint32_t expected[5] = {
        UINT32_C(0x0041), UINT32_C(0x00E9), UINT32_C(0x4E2D), UINT32_C(0x6587), UINT32_C(0x1F680),
    };
    size_t off = 0U;
    for (size_t i = 0U; i < 5U; i++) {
        gishur_base_utf8_decoded dec = gishur_base_utf8_decode(sample, sample_len, off);
        CHECK(dec.status == SUHUSH_UTF8_OK);
        CHECK(dec.codepoint == expected[i]);
        off += dec.byte_len;
    }
    CHECK(off == sample_len);
    CHECK(gishur_base_utf8_decode(sample, sample_len, off).status == SUHUSH_UTF8_EOF);

    const char boundaries[] = "\x00\x7F\xC2\x80\xDF\xBF\xE0\xA0\x80\xED\x9F\xBF\xEE\x80\x80\xEF\xBF\xBF"
                              "\xF0\x90\x80\x80\xF4\x8F\xBF\xBF";
    CHECK(gishur_base_utf8_validate(boundaries, sizeof boundaries - 1U));
    CHECK(gishur_base_utf8_count(boundaries, sizeof boundaries - 1U, &count));
    CHECK(count == 10U);
}

static void test_utf8_invalid(void) {
    struct utf8_case {
        const char *bytes;
        size_t len;
        gishur_base_utf8_status status;
    };
    static const struct utf8_case cases[] = {
        {"\x80", 1U, SUHUSH_UTF8_INVALID_LEAD},
        {"\xBF", 1U, SUHUSH_UTF8_INVALID_LEAD},
        {"\xC0\xAF", 2U, SUHUSH_UTF8_OVERLONG},
        {"\xC1\xBF", 2U, SUHUSH_UTF8_OVERLONG},
        {"\xC2", 1U, SUHUSH_UTF8_TRUNCATED},
        {"\xC2\x20", 2U, SUHUSH_UTF8_INVALID_CONT},
        {"\xE0\x9F\x80", 3U, SUHUSH_UTF8_OVERLONG},
        {"\xE0\xA0", 2U, SUHUSH_UTF8_TRUNCATED},
        {"\xED\xA0\x80", 3U, SUHUSH_UTF8_SURROGATE},
        {"\xED\xBF\xBF", 3U, SUHUSH_UTF8_SURROGATE},
        {"\xF0\x8F\xBF\xBF", 4U, SUHUSH_UTF8_OVERLONG},
        {"\xF0\x90\x80", 3U, SUHUSH_UTF8_TRUNCATED},
        {"\xF4\x90\x80\x80", 4U, SUHUSH_UTF8_OUT_OF_RANGE},
        {"\xF5\x80\x80\x80", 4U, SUHUSH_UTF8_OUT_OF_RANGE},
        {"\xFE", 1U, SUHUSH_UTF8_INVALID_LEAD},
        {"\xFF", 1U, SUHUSH_UTF8_INVALID_LEAD},
    };

    for (size_t i = 0U; i < sizeof cases / sizeof *cases; i++) {
        size_t err_off = 999U;
        gishur_base_utf8_status st = gishur_base_utf8_validate_ex(cases[i].bytes, cases[i].len, &err_off);
        CHECK(st == cases[i].status);
        CHECK(err_off == 0U);
        CHECK(!gishur_base_utf8_validate(cases[i].bytes, cases[i].len));
        size_t cnt = 1234U;
        CHECK(!gishur_base_utf8_count(cases[i].bytes, cases[i].len, &cnt));
        CHECK(cnt == 1234U);
    }

    const char mid_bad[] = "ok\xED\xA0\x80!";
    size_t err_off = 0U;
    CHECK(gishur_base_utf8_validate_ex(mid_bad, sizeof mid_bad - 1U, &err_off) == SUHUSH_UTF8_SURROGATE);
    CHECK(err_off == 2U);
}

int main(void) {
    test_checked_arithmetic();
    test_memory_and_storage();
    test_arena();
    test_utf8_valid();
    test_utf8_invalid();
    printf("test_suhush: all checks passed\n");
    return 0;
}
