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

static void check_grapheme_breaks(const char *utf8, size_t len, const size_t *breaks, size_t break_count) {
    CHECK(break_count >= 1U && breaks[0] == 0U && breaks[break_count - 1U] == len);

    size_t pos = 0U;
    for (size_t i = 1U; i < break_count; i++) {
        size_t nxt = gishur_base_grapheme_next(utf8, len, pos);
        CHECK(nxt == breaks[i]);
        pos = nxt;
    }
    CHECK(gishur_base_grapheme_next(utf8, len, len) == len);
    CHECK(gishur_base_grapheme_next(utf8, len, len + 5U) == len);

    pos = len;
    for (size_t i = break_count - 1U; i > 0U; i--) {
        size_t prv = gishur_base_grapheme_prev(utf8, len, pos);
        CHECK(prv == breaks[i - 1U]);
        pos = prv;
    }
    CHECK(gishur_base_grapheme_prev(utf8, len, 0U) == 0U);
    if (break_count > 1U) {
        CHECK(gishur_base_grapheme_prev(utf8, len, len + 7U) == breaks[break_count - 2U]);
    }

    for (size_t i = 0U; i + 1U < break_count; i++) {
        size_t cs = breaks[i];
        size_t ce = breaks[i + 1U];
        for (size_t b = cs; b < ce; b++) {
            CHECK(gishur_base_grapheme_snap(utf8, len, b) == cs);
            CHECK(gishur_base_grapheme_next(utf8, len, b) == ce);
            if (b > cs) {
                CHECK(gishur_base_grapheme_prev(utf8, len, b) == cs);
            } else if (i > 0U) {
                CHECK(gishur_base_grapheme_prev(utf8, len, b) == breaks[i - 1U]);
            } else {
                CHECK(gishur_base_grapheme_prev(utf8, len, b) == 0U);
            }
        }
    }
    CHECK(gishur_base_grapheme_snap(utf8, len, len) == len);
    CHECK(gishur_base_grapheme_snap(utf8, len, len + 3U) == len);
}

static void test_uax29_graphemes(void) {
    CHECK(gishur_base_grapheme_next(NULL, 0U, 0U) == 0U);
    CHECK(gishur_base_grapheme_next(NULL, 8U, 2U) == 8U);
    CHECK(gishur_base_grapheme_prev(NULL, 8U, 2U) == 0U);
    CHECK(gishur_base_grapheme_snap(NULL, 8U, 2U) == 0U);
    CHECK(gishur_base_grapheme_next("", 0U, 0U) == 0U);
    CHECK(gishur_base_grapheme_prev("", 0U, 0U) == 0U);
    CHECK(gishur_base_grapheme_snap("", 0U, 0U) == 0U);

    const char ascii[] = "abc";
    const size_t b_ascii[] = {0U, 1U, 2U, 3U};
    check_grapheme_breaks(ascii, 3U, b_ascii, 4U);

    const char crlf[] = "a\r\nb\n\r\r\xCC\x81";
    const size_t b_crlf[] = {0U, 1U, 3U, 4U, 5U, 6U, 7U, 9U};
    check_grapheme_breaks(crlf, sizeof crlf - 1U, b_crlf, sizeof b_crlf / sizeof *b_crlf);

    const char accents[] = "cafe\xCC\x81"
                           "a\xCC\x81\xCC\x82";
    const size_t b_accents[] = {0U, 1U, 2U, 3U, 6U, 11U};
    check_grapheme_breaks(accents, sizeof accents - 1U, b_accents, sizeof b_accents / sizeof *b_accents);

    /* Family ZWJ emoji + rainbow flag + skin-tone astronaut + heart on fire. */
    const char zwj[] = "\xF0\x9F\x91\xA8\xE2\x80\x8D\xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F\x91\xA7\xE2\x80\x8D\xF0\x9F"
                       "\x91\xA6"
                       "\xF0\x9F\x8F\xB3\xEF\xB8\x8F\xE2\x80\x8D\xF0\x9F\x8C\x88"
                       "\xF0\x9F\x91\xA9\xF0\x9F\x8F\xBD\xE2\x80\x8D\xF0\x9F\x9A\x80"
                       "\xE2\x9D\xA4\xEF\xB8\x8F\xE2\x80\x8D\xF0\x9F\x94\xA5";
    const size_t b_zwj[] = {0U, 25U, 39U, 54U, 67U};
    check_grapheme_breaks(zwj, sizeof zwj - 1U, b_zwj, sizeof b_zwj / sizeof *b_zwj);

    /* Non-ExtPict + ZWJ + ExtPict breaks after ZWJ (GB9 keeps ZWJ with 'a', GB11 does not join). */
    const char non_pic_zwj[] = "a\xE2\x80\x8D\xF0\x9F\x98\x80";
    const size_t b_non_pic[] = {0U, 4U, 8U};
    check_grapheme_breaks(non_pic_zwj, sizeof non_pic_zwj - 1U, b_non_pic, sizeof b_non_pic / sizeof *b_non_pic);

    /* Regional flags: BR + US + lone BR-first RI. */
    const char flags[] = "\xF0\x9F\x87\xA7\xF0\x9F\x87\xB7\xF0\x9F\x87\xBA\xF0\x9F\x87\xB8\xF0\x9F\x87\xA7";
    const size_t b_flags[] = {0U, 8U, 16U, 20U};
    check_grapheme_breaks(flags, sizeof flags - 1U, b_flags, sizeof b_flags / sizeof *b_flags);

    /* Hangul Jamo L+V+T, LV+T, and precomposed syllables. */
    const char hangul[] = "\xE1\x84\x80\xE1\x85\xA1\xE1\x86\xA8"
                          "\xEA\xB0\x80\xE1\x86\xA8"
                          "\xED\x95\x9C\xEA\xB8\x80";
    const size_t b_hangul[] = {0U, 9U, 15U, 18U, 21U};
    check_grapheme_breaks(hangul, sizeof hangul - 1U, b_hangul, sizeof b_hangul / sizeof *b_hangul);

    /* Thai combining marks: ก็ (1), ผู้ (1), ไทย (3), กรุงเทพฯ (7), คำ (1 via U+0E33 SpacingMark). */
    const char thai_ko[] = "\xE0\xB8\x81\xE0\xB9\x87";
    const size_t b_thai_ko[] = {0U, 6U};
    check_grapheme_breaks(thai_ko, sizeof thai_ko - 1U, b_thai_ko, 2U);

    const char thai_phu[] = "\xE0\xB8\x9C\xE0\xB8\xB9\xE0\xB9\x89";
    const size_t b_thai_phu[] = {0U, 9U};
    check_grapheme_breaks(thai_phu, sizeof thai_phu - 1U, b_thai_phu, 2U);

    const char thai_word[] = "\xE0\xB9\x84\xE0\xB8\x97\xE0\xB8\xA2";
    const size_t b_thai_word[] = {0U, 3U, 6U, 9U};
    check_grapheme_breaks(thai_word, sizeof thai_word - 1U, b_thai_word, 4U);

    const char thai_bkk[] = "\xE0\xB8\x81\xE0\xB8\xA3\xE0\xB8\xB8\xE0\xB8\x87\xE0\xB9\x80\xE0\xB8\x97\xE0\xB8\x9E"
                            "\xE0\xB8\xAF";
    const size_t b_thai_bkk[] = {0U, 3U, 9U, 12U, 15U, 18U, 21U, 24U};
    check_grapheme_breaks(thai_bkk, sizeof thai_bkk - 1U, b_thai_bkk, sizeof b_thai_bkk / sizeof *b_thai_bkk);

    const char thai_kham[] = "\xE0\xB8\x84\xE0\xB8\xB3";
    const size_t b_thai_kham[] = {0U, 6U};
    check_grapheme_breaks(thai_kham, sizeof thai_kham - 1U, b_thai_kham, 2U);

    /* Devanagari GB9c conjunct (नमस्ते = न + म + स्ते) and SpacingMark (का). */
    const char devanagari[] = "\xE0\xA4\xA8\xE0\xA4\xAE\xE0\xA4\xB8\xE0\xA5\x8D\xE0\xA4\xA4\xE0\xA5\x87"
                              "\xE0\xA4\x95\xE0\xA4\xBE";
    const size_t b_dev[] = {0U, 3U, 6U, 18U, 24U};
    check_grapheme_breaks(devanagari, sizeof devanagari - 1U, b_dev, sizeof b_dev / sizeof *b_dev);

    /* Arabic harakat + Prepend (U+0600 + Arabic digit 1). */
    const char arabic[] = "\xD9\x85\xD9\x8E\xD8\xB1\xD9\x92\xD8\x80\xD9\xA1";
    const size_t b_arabic[] = {0U, 4U, 8U, 12U};
    check_grapheme_breaks(arabic, sizeof arabic - 1U, b_arabic, sizeof b_arabic / sizeof *b_arabic);

    /* Invalid and truncated UTF-8 bytes make strict progress with exact forward/backward parity. */
    const char bad[] = "A\x80\xFF\xC0\xAF\xED\xA0\x80\xF0\x9F\x80"
                       "B\xCC\x81";
    const size_t b_bad[] = {0U, 1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U, 9U, 10U, 11U, 14U};
    check_grapheme_breaks(bad, sizeof bad - 1U, b_bad, sizeof b_bad / sizeof *b_bad);
}

static void test_uax29_words_and_long_strings(void) {
    size_t s = 99U;
    size_t e = 99U;
    gishur_base_word_bounds(NULL, 0U, 0U, &s, &e);
    CHECK(s == 0U && e == 0U);
    gishur_base_word_bounds("hi", 2U, 2U, &s, &e);
    CHECK(s == 2U && e == 2U);
    gishur_base_word_bounds("hi", 2U, 0U, NULL, &e);
    CHECK(e == 2U);
    gishur_base_word_bounds("hi", 2U, 0U, &s, NULL);
    CHECK(s == 0U);

    const char prose[] = "  don't 3.14 foo...bar foo_bar  ";
    size_t plen = sizeof prose - 1U;
    CHECK(gishur_base_word_next(prose, plen, 0U) == 7U);
    CHECK(gishur_base_word_next(prose, plen, 7U) == 12U);
    CHECK(gishur_base_word_next(prose, plen, 12U) == 16U);
    CHECK(gishur_base_word_next(prose, plen, 16U) == 19U);
    CHECK(gishur_base_word_next(prose, plen, 19U) == 22U);
    CHECK(gishur_base_word_next(prose, plen, 22U) == 30U);
    CHECK(gishur_base_word_next(prose, plen, 30U) == plen);

    CHECK(gishur_base_word_prev(prose, plen, plen) == 23U);
    CHECK(gishur_base_word_prev(prose, plen, 23U) == 19U);
    CHECK(gishur_base_word_prev(prose, plen, 19U) == 16U);
    CHECK(gishur_base_word_prev(prose, plen, 16U) == 13U);
    CHECK(gishur_base_word_prev(prose, plen, 13U) == 8U);
    CHECK(gishur_base_word_prev(prose, plen, 8U) == 2U);
    CHECK(gishur_base_word_prev(prose, plen, 2U) == 0U);

    gishur_base_word_bounds(prose, plen, 0U, &s, &e);
    CHECK(s == 0U && e == 2U);
    gishur_base_word_bounds(prose, plen, 5U, &s, &e);
    CHECK(s == 2U && e == 7U);
    gishur_base_word_bounds(prose, plen, 9U, &s, &e);
    CHECK(s == 8U && e == 12U);
    gishur_base_word_bounds(prose, plen, 17U, &s, &e);
    CHECK(s == 16U && e == 19U);

    /* Multilingual: accented Latin, Thai, Japanese/CJK, Cyrillic, Arabic, emoji flags. */
    const char multi[] = "cafe\xCC\x81 "
                         "\xE0\xB8\x81\xE0\xB8\xA3\xE0\xB8\xB8\xE0\xB8\x87\xE0\xB9\x80\xE0\xB8\x97\xE0\xB8\x9E\xE0\xB8"
                         "\xAF "
                         "\xE6\x9D\xB1\xE4\xBA\xAC\xE3\x80\x81\xE5\xA4\xA7\xE9\x98\xAA "
                         "\xD0\x9F\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82 "
                         "\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7 "
                         "\xF0\x9F\x87\xA7\xF0\x9F\x87\xB7\xF0\x9F\x87\xBA\xF0\x9F\x87\xB8";
    size_t mlen = sizeof multi - 1U;
    const size_t w_starts[] = {0U, 7U, 32U, 38U, 41U, 48U, 61U, 72U, 80U};
    const size_t w_ends[] = {6U, 31U, 38U, 41U, 47U, 60U, 71U, 80U, 88U};
    size_t wcount = sizeof w_starts / sizeof *w_starts;
    size_t pos = 0U;
    for (size_t i = 0U; i < wcount; i++) {
        pos = gishur_base_word_next(multi, mlen, pos);
        CHECK(pos == w_ends[i]);
    }
    pos = mlen;
    for (size_t i = wcount; i-- > 0U;) {
        pos = gishur_base_word_prev(multi, mlen, pos);
        CHECK(pos == w_starts[i]);
    }
    for (size_t i = 0U; i < wcount; i++) {
        for (size_t b = w_starts[i]; b < w_ends[i]; b++) {
            gishur_base_word_bounds(multi, mlen, b, &s, &e);
            CHECK(s == w_starts[i] && e == w_ends[i]);
        }
    }

    /* Long string > 100,000 bytes (zero fixed stack break arrays) + 5,001-byte single cluster. */
    const char unit[] = "e\xCC\x81 \xE0\xB8\x81\xE0\xB9\x87 ";
    size_t unit_len = sizeof unit - 1U;
    size_t reps = 11000U;
    size_t total = reps * unit_len;
    char *big = (char *)malloc(total);
    CHECK(big != NULL);
    for (size_t i = 0U; i < reps; i++) {
        gishur_base_copy(big + i * unit_len, unit, unit_len);
    }
    size_t gcount = 0U;
    pos = 0U;
    while (pos < total) {
        size_t nxt = gishur_base_grapheme_next(big, total, pos);
        CHECK(nxt > pos && nxt <= total);
        pos = nxt;
        gcount++;
    }
    CHECK(gcount == reps * 4U);
    size_t gback = 0U;
    while (pos > 0U) {
        size_t prv = gishur_base_grapheme_prev(big, total, pos);
        CHECK(prv < pos);
        pos = prv;
        gback++;
    }
    CHECK(gback == gcount);
    size_t wfwd = 0U;
    while (pos < total) {
        size_t nxt = gishur_base_word_next(big, total, pos);
        CHECK(nxt > pos && nxt <= total);
        pos = nxt;
        wfwd++;
    }
    CHECK(wfwd == reps * 2U + 1U);
    free(big);

    size_t huge_cluster_len = 1U + 2500U * 2U;
    char *huge_cluster = (char *)malloc(huge_cluster_len);
    CHECK(huge_cluster != NULL);
    huge_cluster[0] = 'a';
    for (size_t i = 0U; i < 2500U; i++) {
        huge_cluster[1U + i * 2U] = (char)0xCC;
        huge_cluster[2U + i * 2U] = (char)0x81;
    }
    CHECK(gishur_base_grapheme_next(huge_cluster, huge_cluster_len, 0U) == huge_cluster_len);
    CHECK(gishur_base_grapheme_snap(huge_cluster, huge_cluster_len, 2500U) == 0U);
    CHECK(gishur_base_grapheme_prev(huge_cluster, huge_cluster_len, huge_cluster_len) == 0U);
    free(huge_cluster);
}

int main(void) {
    test_checked_arithmetic();
    test_memory_and_storage();
    test_arena();
    test_utf8_valid();
    test_utf8_invalid();
    test_uax29_graphemes();
    test_uax29_words_and_long_strings();
    printf("test_suhush: all checks passed\n");
    return 0;
}
