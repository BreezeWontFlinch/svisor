#ifndef __SVISOR_H_AMD64_EPT
#define __SVISOR_H_AMD64_EPT

#include <types.h>
#include <pmem.h>

#define EPT_READ            (1ULL << 0)
#define EPT_WRITE           (1ULL << 1)
#define EPT_EXECUTE         (1ULL << 2)
#define EPT_MEM_TYPE_WB     (6ULL)
#define EPT_HUGE_PAGE       (1ULL << 7)
#define EPT_ACCESSED        (1ULL << 8)
#define EPT_DIRTY           (1ULL << 9)
#define EPT_EXECUTE_USER    (1ULL << 10)

#define EPT_ADDR_MASK       0x000FFFFFFFFFF000
#define EPT_FLAGS_MASK      (~EPT_ADDR_MASK)

typedef u64 epte_t;

typedef page_t *(*alloc_new_pt_page_t)();

typedef struct {
    epte_t *pml4_start;
    alloc_new_pt_page_t alloc;
} ept_builder;

void ept_builder_map_linear(ept_builder *builder, u64 gpa_start, u64 hpa_start, u64 size, u64 perms);

static bool epte_is_present(u64 entry) { return entry & EPT_READ; }
static bool epte_is_huge(u64 entry) { return entry & EPT_HUGE_PAGE; }
static u64 epte_get_address(u64 entry) { return entry & EPT_ADDR_MASK; }

#endif