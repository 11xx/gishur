#ifdef __clang__
#pragma STDC FP_CONTRACT OFF
#endif

#include <stddef.h>
#include <stdint.h>

extern float roundf(float x);
extern float fmaxf(float a, float b);
extern void *memcpy(void *dst, const void *src, size_t n);

static unsigned char scratch_dst[64];
static unsigned char scratch_src[64];

float bad_libcall_entry(float a, float b, size_t n);

/* Negative qualification probe: intentionally references freestanding-banned libcalls. */
__attribute__((export_name("bad_libcall_entry"))) float bad_libcall_entry(float a, float b, size_t n) {
    if (n > sizeof scratch_dst) {
        n = sizeof scratch_dst;
    }
    memcpy(scratch_dst, scratch_src, n);
    return roundf(fmaxf(a, b)) + (float)scratch_dst[0];
}
