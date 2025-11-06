#include <mem.h>
#include "amd64/cpu.h"
#include "mreg.h"
#include "panic.h"
#include <container.h>
#include <types.h>
#include <handover.h>
#include <pmem.h>
#include <cpu.h>

size_t phys_pages_num;
memory_region_t *mem_regs;
int mem_regs_num;

static struct {
    struct list_elem free_lists[MAX_BUDDY_ORDER];
    size_t free_page_num;
} buddy_allocator;

static page_t *get_buddy(page_t *page, u8 order) {
    u64 pfn = PAGE_TO_PFN(page);
    u64 buddy_pfn = pfn ^ (1UL << order);
    return PFN_TO_PAGE(buddy_pfn);
}

static void set_block_metadata(page_t *block, u8 order, bool is_free) {
    size_t num_pages = 1UL << order;
    for (size_t i = 0; i < num_pages; i++) {
        if (is_free) {
            block[i].flag |= PAGE_ISFREE;
            block[i].buddy_allocator.order = order;
        } else {
            block[i].flag &= ~PAGE_ISFREE;
        }
    }
}

page_t *alloc_pages(u8 order) {
    PANIC_IF(order >= MAX_BUDDY_ORDER, "Invalid allocation order");

    irq_status_t old_irq = irq_store_and_disable();

    u8 current_order = order;
    while (current_order < MAX_BUDDY_ORDER) {
        if (buddy_allocator.free_lists[current_order].next != NULL) {
            break;
        }
        current_order++;
    }

    if (current_order >= MAX_BUDDY_ORDER) {
        irq_restore(old_irq);
        return NULL;
    }

    struct list_elem *elem = list_pop(&buddy_allocator.free_lists[current_order]);
    page_t *block = list_elem(page_t, buddy_allocator.free_list, elem);

    while (current_order > order) {
        current_order--;

        u64 pfn = PAGE_TO_PFN(block);
        u64 buddy_pfn = pfn ^ (1UL << current_order);
        page_t *buddy = PFN_TO_PAGE(buddy_pfn);

        set_block_metadata(buddy, current_order, true);
        list_push(&buddy_allocator.free_lists[current_order], &buddy->buddy_allocator.free_list);
    }

    set_block_metadata(block, order, false);

    buddy_allocator.free_page_num -= (1UL << order);

    irq_restore(old_irq);
    return block;
}

void free_pages(page_t *page, u8 order) {
    irq_status_t old_irq = irq_store_and_disable();
    PANIC_IF(page->flag & PAGE_ISFREE, "freeing a free page");
    PANIC_IF(order >= MAX_BUDDY_ORDER, "invalid order");

    buddy_allocator.free_page_num += (1UL << order);

    while (order < MAX_BUDDY_ORDER - 1) {
        page_t *buddy = get_buddy(page, order);

        if (!(buddy->flag & PAGE_ISFREE) || buddy->buddy_allocator.order != order) {
            break;
        }

        PANIC_IF(!list_remove(&buddy_allocator.free_lists[order], &buddy->buddy_allocator.free_list), "?");

        if (PAGE_TO_PFN(buddy) < PAGE_TO_PFN(page)) {
            page = buddy;
        }

        order++;
    }

    set_block_metadata(page, order, true);
    list_push(&buddy_allocator.free_lists[order], &page->buddy_allocator.free_list);

    irq_restore(old_irq);
}

void fetch_page(page_t *page) {
    PANIC_IF(page == NULL, "fetching a NULL page");
    irq_status_t old_irq = irq_store_and_disable();
    PANIC_IF(!(page->flag & PAGE_ISFREE), "fetching a non-free page");

    u8 initial_order = page->buddy_allocator.order;
    
    u64 pfn = PAGE_TO_PFN(page);
    u64 block_head_pfn = pfn & ~((1UL << initial_order) - 1);
    page_t *block_to_split = PFN_TO_PAGE(block_head_pfn);
    
    PANIC_IF(!(block_to_split->flag & PAGE_ISFREE) || block_to_split->buddy_allocator.order != initial_order, "inconsistent metadata");

    u8 current_order = block_to_split->buddy_allocator.order;
    list_remove(&buddy_allocator.free_lists[current_order], &block_to_split->buddy_allocator.free_list);

    while (current_order > 0) {
        current_order--;

        u64 buddy_pfn = PAGE_TO_PFN(block_to_split) ^ (1UL << current_order);
        page_t *buddy = PFN_TO_PAGE(buddy_pfn);

        if (pfn >= buddy_pfn && pfn < buddy_pfn + (1UL << current_order)) {
            page_t *page_to_free = block_to_split;
            set_block_metadata(page_to_free, current_order, true);
            list_push(&buddy_allocator.free_lists[current_order], &page_to_free->buddy_allocator.free_list);
            block_to_split = buddy;
        } else {
            set_block_metadata(buddy, current_order, true);
            list_push(&buddy_allocator.free_lists[current_order], &buddy->buddy_allocator.free_list);
        }
    }

    PANIC_IF(block_to_split != page, "final page mismatch");
    
    set_block_metadata(page, 0, false);

    buddy_allocator.free_page_num--;

    irq_restore(old_irq);
}