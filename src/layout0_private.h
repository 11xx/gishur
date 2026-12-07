#ifndef LAYOUT0_PRIVATE_H
#define LAYOUT0_PRIVATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "base/base.h"
#include "layout0.h"

typedef struct lyt0_cache_key {
    lyt0_id id;
    lyt0_rev decl_rev;
    lyt0_rev env_rev;
    uint32_t max_w_bits;
    uint32_t max_h_bits;
    uint32_t style_id;
    uint32_t flags;
} lyt0_cache_key;

typedef struct lyt0_cache_entry {
    lyt0_cache_key key;
    lyt0_paragraph_result result;
    bool occupied;
} lyt0_cache_entry;

struct lyt0_cache {
    lyt0_cache_entry *entries;
    uint32_t capacity;
    uint32_t count;
    uint64_t hits;
    uint64_t misses;
    uint64_t evictions;
};

typedef struct lyt0_output_slot {
    lyt0_box *boxes;
    lyt0_reasons *reasons;
    lyt0_id *ids;
    lyt0_attach *attachments;
    lyt0_paragraph_entry *paragraphs;
    uint64_t sequence;
    float viewport_width;
    float viewport_height;
    uint32_t mode_flags;
    uint32_t node_count;
    uint32_t attach_count;
    uint32_t paragraph_count;
} lyt0_output_slot;

typedef struct lyt0_scratch {
    uint32_t *first_child;
    uint32_t *last_child;
    uint32_t *next_sibling;
    uint32_t *child_count;
    uint32_t *depth;
    uint32_t *topo_order;
    uint8_t *visited;
    float *width;
    float *min_width;
    float *height;
    float *min_height;
    float *pos_x;
    float *pos_y;
    uint8_t *reason_x;
    uint8_t *reason_y;
    uint32_t *box_flags;
    uint32_t *para_index;
    uint32_t *work_children;
    uint8_t *work_active;
} lyt0_scratch;

struct lyt0_ctx {
    lyt0_limits limits;
    CBASE0_SYM(arena) arena;
    lyt0_output_slot slots[2];
    uint32_t active_slot;
    uint64_t next_sequence;
    struct lyt0_cache cache;

    lyt0_decl *staged_decls;
    lyt0_attach *staged_attachments;
    uint32_t staged_decl_count;
    uint32_t staged_attach_count;
    lyt0_solve_config staged_config;
    bool building_frame;

    lyt0_decl *retained_decls;
    lyt0_attach *retained_attachments;
    uint32_t retained_decl_count;
    uint32_t retained_attach_count;

    lyt0_scratch scratch;
};

void lyt0_internal_cache_init(struct lyt0_cache *cache, lyt0_cache_entry *entries, uint32_t capacity);
void lyt0_internal_cache_clear(struct lyt0_cache *cache);
bool lyt0_internal_cache_lookup(struct lyt0_cache *cache, const lyt0_cache_key *key, lyt0_paragraph_result *out_result);
void lyt0_internal_cache_store(struct lyt0_cache *cache, const lyt0_cache_key *key,
                               const lyt0_paragraph_result *result);

lyt0_status lyt0_internal_solve_tree(lyt0_ctx *ctx, const lyt0_solve_config *config, const lyt0_decl *decls,
                                     uint32_t decl_count, const lyt0_attach *attachments, uint32_t attach_count,
                                     lyt0_output_slot *dst_slot);

#endif
