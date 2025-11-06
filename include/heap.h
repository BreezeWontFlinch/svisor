#ifndef __SVISOR_H_HEAP
#define __SVISOR_H_HEAP

#include "container.h"
#include "types.h"

/* for now sz must be within [0, 1 << MAX_BUDDY_ORDER + 12] */
void *kmalloc(int sz);

void kfree(void *ptr);

#define KUNIT_BUCK_ALWAYS_ALLOC_FIRST_FREE 0x01
#define KUNIT_BUCK_DISABLE_AUTOMATIC_FILLING 0x02

typedef struct {
    struct list_elem elem;
} kunit_free_t;

typedef struct {
    u32 flag;

    u32 unit_size; // currently only unit_size <= PAGE_SIZE is allowed

    struct list_elem cached_unit_list;

    int curr_cached_unit_num;

    int max_cached_unit_num;
} kunit_bucket_t;


void kunit_bucket_init(kunit_bucket_t *bucket, u32 flag, u32 unit_size, u32 max_cached_unit_num);

void *kunit_bucket_alloc(kunit_bucket_t *bucket);

void kunit_bucket_free(kunit_bucket_t *bucket, void *unit);

void kunit_bucket_fill(kunit_bucket_t *bucket);

#endif