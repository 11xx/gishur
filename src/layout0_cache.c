#ifdef __clang__
#pragma STDC FP_CONTRACT OFF
#endif

#ifdef __FAST_MATH__
#error "layout0 requires IEEE-754 floating-point arithmetic; disable -ffast-math"
#endif

#include "src/layout0_private.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

static uint64_t cache_key_hash(const lyt0_cache_key *key) {
    uint64_t h = CBASE0_SYM(hash64_init)();
    h = CBASE0_SYM(hash64_u64)(h, key->id.value);
    h = CBASE0_SYM(hash64_u64)(h, key->decl_rev.value);
    h = CBASE0_SYM(hash64_u64)(h, key->env_rev.value);
    h = CBASE0_SYM(hash64_u32)(h, key->max_w_bits);
    h = CBASE0_SYM(hash64_u32)(h, key->max_h_bits);
    h = CBASE0_SYM(hash64_u32)(h, key->style_id);
    h = CBASE0_SYM(hash64_u32)(h, key->flags);
    h ^= h >> 33U;
    h *= UINT64_C(0xff51afd7ed558ccd);
    h ^= h >> 33U;
    return h;
}

static bool cache_key_equal(const lyt0_cache_key *a, const lyt0_cache_key *b) {
    return a->id.value == b->id.value && a->decl_rev.value == b->decl_rev.value &&
           a->env_rev.value == b->env_rev.value && a->max_w_bits == b->max_w_bits && a->max_h_bits == b->max_h_bits &&
           a->style_id == b->style_id && a->flags == b->flags;
}

void lyt0_internal_cache_init(struct lyt0_cache *cache, lyt0_cache_entry *entries, uint32_t capacity) {
    cache->entries = entries;
    cache->capacity = capacity;
    cache->count = 0U;
    cache->hits = 0U;
    cache->misses = 0U;
    cache->evictions = 0U;
    if (entries != NULL && capacity > 0U) {
        CBASE0_SYM(zero)(entries, (size_t)capacity * sizeof *entries);
    }
}

void lyt0_internal_cache_clear(struct lyt0_cache *cache) {
    if (cache->entries != NULL && cache->capacity > 0U) {
        CBASE0_SYM(zero)(cache->entries, (size_t)cache->capacity * sizeof *cache->entries);
    }
    cache->count = 0U;
}

bool lyt0_internal_cache_lookup(struct lyt0_cache *cache, const lyt0_cache_key *key,
                                lyt0_paragraph_result *out_result) {
    if (cache->entries == NULL || cache->capacity == 0U) {
        cache->misses++;
        return false;
    }
    uint32_t slot = (uint32_t)(cache_key_hash(key) % (uint64_t)cache->capacity);
    const lyt0_cache_entry *entry = &cache->entries[slot];
    if (entry->occupied && cache_key_equal(&entry->key, key)) {
        cache->hits++;
        CBASE0_SYM(copy)(out_result, &entry->result, sizeof *out_result);
        return true;
    }
    cache->misses++;
    return false;
}

void lyt0_internal_cache_store(struct lyt0_cache *cache, const lyt0_cache_key *key,
                               const lyt0_paragraph_result *result) {
    if (cache->entries == NULL || cache->capacity == 0U) {
        return;
    }
    uint32_t slot = (uint32_t)(cache_key_hash(key) % (uint64_t)cache->capacity);
    lyt0_cache_entry *entry = &cache->entries[slot];
    if (entry->occupied) {
        if (!cache_key_equal(&entry->key, key)) {
            cache->evictions++;
        }
    } else {
        cache->count++;
    }
    CBASE0_SYM(copy)(&entry->key, key, sizeof entry->key);
    CBASE0_SYM(copy)(&entry->result, result, sizeof entry->result);
    entry->occupied = true;
}
