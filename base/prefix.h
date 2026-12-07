#ifndef BASE_PREFIX_H
#define BASE_PREFIX_H

#ifndef CBASE0_PREFIX
#ifdef LYT0_BASE_PREFIX
#define CBASE0_PREFIX LYT0_BASE_PREFIX
#else
#define CBASE0_PREFIX cbase0_
#endif
#endif

#define CBASE0_CAT_RAW(a, b) a##b
#define CBASE0_CAT(a, b) CBASE0_CAT_RAW(a, b)
#define CBASE0_SYM(name) CBASE0_CAT(CBASE0_PREFIX, name)

#ifndef CBASE0_API
#define CBASE0_API
#endif

#ifdef __cplusplus
#define CBASE0_STATIC_ASSERT(cond, msg) static_assert(cond, msg)
#else
#define CBASE0_STATIC_ASSERT(cond, msg) _Static_assert(cond, msg)
#endif

#endif
