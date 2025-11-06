#include "amd64/cpu.h"
#include "mem.h"
#include "container.h"
#include "types.h"
#include <heap.h>
#include <pmem.h>
#include <mem.h>
#include <panic.h>
#include <string.h>

static u8 size_to_order(size_t size) {
    if (size == 0) {
        return 0;
    }

    size_t num_pages = (size + PAGE_SIZE - 1) / PAGE_SIZE;

    u8 order = 0;
    size_t block_size_in_pages = 1;
    while (block_size_in_pages < num_pages) {
        block_size_in_pages <<= 1;
        order++;
        if (order >= MAX_BUDDY_ORDER) {
            panic("Allocation size too large");
        }
    }
    return order;
}

void *kmalloc(int sz) {
    if (sz <= 0) {
        return NULL;
    }

    u8 order = size_to_order(sz);

    page_t *page = alloc_pages(order);
    if (!page) {
        // Out of memory
        return NULL;
    }
    page->flag |= PAGE_ISKMALLOCKED;
    page->kmalloc_meta.page_order = order;

    return PAGE_TO_VIRT(page);
}

void kfree(void *ptr) {
    if (!ptr) {
        return;
    }

    page_t *page = VIRT_TO_PAGE(ptr);
    PANIC_IF(!(page->flag & PAGE_ISKMALLOCKED), "meow?");
    
    free_pages(page, page->kmalloc_meta.page_order);
}

static page_t *kunit_bucket_get_new_page(kunit_bucket_t *bucket) {
    if (bucket->flag & KUNIT_BUCK_ALWAYS_ALLOC_FIRST_FREE) {
        for (size_t i = 0; i < phys_pages_num; i++) {
            page_t *p = PFN_TO_PAGE(i);
            if (p->flag & PAGE_ISFREE) {
                fetch_page(p);

                return p;
            }
        }

        return NULL;
    } else {
        return alloc_pages(0);
    }
}

void kunit_bucket_fill(kunit_bucket_t *bucket) {
    const int unit_per_page = PAGE_SIZE / bucket->unit_size;

    while (bucket->curr_cached_unit_num < bucket->max_cached_unit_num) {
        page_t *p = kunit_bucket_get_new_page(bucket);
        PANIC_IF(p == NULL, "oom");

        p->flag |= PAGE_ISBUCKETED;
        p->kbucket_meta.bucket = bucket;
        p->kbucket_meta.free_unit_num = unit_per_page;
        p->kbucket_meta.compact_freeing_num = 0;

        char *p_va = PAGE_TO_VIRT(p);
        for (int i = 0; i < unit_per_page; i++) {
            kunit_free_t *u = (kunit_free_t*) (p_va + i * bucket->unit_size);

            bucket->curr_cached_unit_num++;
            list_push(&bucket->cached_unit_list, &u->elem);
        }
    }
}

void kunit_bucket_init(kunit_bucket_t *bucket, u32 flag, u32 unit_size, u32 max_cached_unit_num) {
    memset(bucket, 0, sizeof(*bucket));
    bucket->flag = flag;
    bucket->unit_size = unit_size;
    bucket->max_cached_unit_num = max_cached_unit_num;

    if (!(bucket->flag & KUNIT_BUCK_DISABLE_AUTOMATIC_FILLING)) {
        kunit_bucket_fill(bucket);
    }
}

void *kunit_bucket_alloc(kunit_bucket_t *bucket) {
    if (bucket->curr_cached_unit_num == 0) {
        if (!(bucket->flag & KUNIT_BUCK_DISABLE_AUTOMATIC_FILLING)) {
            kunit_bucket_fill(bucket);
        } else {
            return NULL;
        }
    }

    kunit_free_t *u = list_elem(kunit_free_t, elem, list_pop(&bucket->cached_unit_list));
    bucket->curr_cached_unit_num--;
    VIRT_TO_PAGE((void*) u)->kbucket_meta.free_unit_num--;
    return (void*) u;
}

static void kunit_bucket_free_bucket_page(page_t *page) {
    page->flag &= ~PAGE_ISBUCKETED;
    free_pages(page, 0);
}

static void kunit_bucket_compact(kunit_bucket_t *bucket) {
    irq_status_t old_irq = irq_store_and_disable();

    const int unit_per_page = PAGE_SIZE / bucket->unit_size;
    struct list_elem *free_elem = bucket->cached_unit_list.next;
    struct list_elem *last_elem = &bucket->cached_unit_list;

    while (free_elem) {
        kunit_free_t *u = list_elem(kunit_free_t, elem, free_elem);
        page_t *page = VIRT_TO_PAGE((void*) u);
        
        free_elem = free_elem->next;
        last_elem->next = free_elem;
        bucket->curr_cached_unit_num--;

        if (++page->kbucket_meta.compact_freeing_num == unit_per_page) {
            kunit_bucket_free_bucket_page(page);
        }
    }

    irq_restore(old_irq);
}

void kunit_bucket_free(kunit_bucket_t *bucket, void *_unit) {
    kunit_free_t *u = _unit;

    list_push(&bucket->cached_unit_list, &u->elem);
    bucket->curr_cached_unit_num++;
    VIRT_TO_PAGE((void*) u)->kbucket_meta.free_unit_num++;

    const int unit_per_page = PAGE_SIZE / bucket->unit_size;
    if (bucket->curr_cached_unit_num > bucket->max_cached_unit_num + unit_per_page) {
        kunit_bucket_compact(bucket);
    }
}
