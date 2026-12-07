#ifdef __clang__
#pragma STDC FP_CONTRACT OFF
#endif

#ifdef __FAST_MATH__
#error "layout0 requires IEEE-754 floating-point arithmetic; disable -ffast-math"
#endif

#ifndef LYT0_BASE_PREFIX
#define LYT0_BASE_PREFIX lyt0_base_
#endif

#include "base/base.c"
#include "src/layout0.c"
#include "src/layout0_cache.c"
#include "src/layout0_solve.c"
#include "src/layout0_tracks.c"
