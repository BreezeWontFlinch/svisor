// physical memory subsystem

#ifndef __SVISOR_H_PHYSMEM
#define __SVISOR_H_PHYSMEM

#include "container.h"
#include "heap.h"
#include <types.h>

#define PAGE_ISFREE 0x1
#define PAGE_ISKMALLOCKED 0x2
#define PAGE_ISBUCKETED 0x4
typedef struct {
    u32 flag;

    union {
        struct { // only active if (flag & PAGE_ISFREE)
            struct list_elem free_list;

            u8 order;
        } buddy_allocator;

        struct { // active if (flag & PAGE_ISKMALLOCKED)
            int page_order; // only valid for the head page
        } kmalloc_meta;

        struct { // active if (flag & PAGE_ISBUCKETED)
            kunit_bucket_t *bucket;

            int free_unit_num;

            int compact_freeing_num;
        } kbucket_meta;
    };
} page_t;

#define MAX_BUDDY_ORDER 11

page_t *alloc_pages(u8 order);

void free_pages(page_t *page, u8 order);

/* fetch a free page directly from the buddy allocator and mark it as allocated */
void fetch_page(page_t *page);

#endif