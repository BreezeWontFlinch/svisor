#ifndef __SVISOR_H_AMD64_SMEM
#define __SVISOR_H_AMD64_SMEM

#include <types.h>
#include <pmem.h>

extern char _kernel_start[];
extern char _kernel_end[];

#define CODE_SIZE ((u64) _kernel_end -(u64) _kernel_start)

#define CODE_VIRT_BASE ((size_t) 0x69000)

#define PAGE_SIZE ((size_t) 0x1000)

/* every page has its own metadata */
#define phys_pages ((page_t*) 0xFFFF800000000000)
#define PHYS_MEM_LINEAR_MAP ((void*) 0xFFFF888000000000)

// Page size definitions
#define PAGE_SIZE_4K    0x1000      // 4 KiB
#define PAGE_SIZE_2M    0x200000    // 2 MiB
#define PAGE_SIZE_1G    0x40000000  // 1 GiB

// Page Table Entry (PTE) flags
#define PTE_PRESENT         (1ULL << 0)   // Page is present in memory
#define PTE_WRITABLE        (1ULL << 1)   // Page is writable
#define PTE_USER            (1ULL << 2)   // Page is accessible by user-mode
#define PTE_WRITE_THROUGH   (1ULL << 3)   // Page has write-through caching
#define PTE_CACHE_DISABLE   (1ULL << 4)   // Page caching is disabled
#define PTE_ACCESSED        (1ULL << 5)   // Page has been accessed
#define PTE_DIRTY           (1ULL << 6)   // Page has been written to (only in final PTE)
#define PTE_HUGE_PAGE       (1ULL << 7)   // Page is a huge page (2M or 1G)
#define PTE_GLOBAL          (1ULL << 8)   // Page is global (not flushed from TLB on CR3 write)
#define PTE_NO_EXECUTE      (1ULL << 63)  // Page cannot be executed (NX bit)

// Masks to extract parts of a PTE
#define PTE_FLAGS_MASK      0x8000000000000FFF // All flag bits, including NX
#define PTE_ADDR_MASK       0x000FFFFFFFFFF000 // Physical address (bits 12-51)

// Virtual Address structure for 4-level paging (48-bit addresses)
// 63 -------- 48 | 47 -- 39 | 38 -- 30 | 29 -- 21 | 20 -- 12 | 11 -- 0
// Sign Extension | PML4 Idx | PDPT Idx | PD Idx   | PT Idx   | Offset
#define VA_OFFSET_MASK      0xFFF
#define VA_PT_INDEX_SHIFT   12
#define VA_PD_INDEX_SHIFT   21
#define VA_PDPT_INDEX_SHIFT 30
#define VA_PML4_INDEX_SHIFT 39
#define VA_INDEX_MASK       0x1FF // 9 bits for each index

// Type alias for a page table entry for clarity
typedef u64 pte_t;

// --- Inline Helper Functions for PTE Manipulation ---

// Checks if a page is present
static inline bool pte_is_present(pte_t entry) {
    return entry & PTE_PRESENT;
}

// Checks if a page is a huge page (2M/1G)
static inline bool pte_is_huge(pte_t entry) {
    return entry & PTE_HUGE_PAGE;
}

// Extracts the physical address from a PTE
static inline u64 pte_get_address(pte_t entry) {
    return entry & PTE_ADDR_MASK;
}

// Extracts the flags from a PTE
static inline u64 pte_get_flags(pte_t entry) {
    return entry & PTE_FLAGS_MASK;
}

// Sets the physical address in a PTE pointer
static inline void pte_set_address(pte_t* entry, u64 addr) {
    *entry = (*entry & PTE_FLAGS_MASK) | (addr & PTE_ADDR_MASK);
}

// Sets flags in a PTE pointer
static inline void pte_set_flags(pte_t* entry, u64 flags) {
    *entry = (*entry & PTE_ADDR_MASK) | (flags & PTE_FLAGS_MASK);
}

typedef struct {
    bool (*is_present)(u64 entry);
    bool (*is_huge)(u64 entry);
    u64 (*get_address)(u64 entry);
} page_table_format_t;

typedef struct {
    void *context;
    u64* (*map_table)(void *context, u64 table_phys_addr);
} address_space_t;


typedef struct {
    // Creates an entry that points to a next-level table.
    u64 (*make_table_entry)(u64 table_phys_addr);
    // Creates a final leaf entry (4K, 2M, or 1G) mapping to a target address.
    u64 (*make_leaf_entry)(u64 target_phys_addr, u64 perms, bool is_huge);
} page_table_builder_ops_t;

typedef struct {
    u64 *pml4_start;
    page_t *(*alloc)();
} page_table_builder_t;


bool translate_va_to_pa(u64 pml4_hpa, u64 va, u64 *out_pa);
bool translate_gpa_to_hpa(u64 eptp, u64 gpa, u64 *out_hpa);
bool translate_gva_to_hpa(u64 guest_cr3, u64 eptp, u64 gva, u64 *out_hpa);

void generic_builder_map_linear(page_table_builder_t *builder,
                                const page_table_format_t *format,
                                const page_table_builder_ops_t *ops,
                                u64 virt_start, u64 phys_start, u64 size, u64 perms);

void pt_map_linear(page_table_builder_t *builder, u64 virt_start, u64 phys_start, u64 size, u64 perms);
void ept_map_linear(page_table_builder_t *builder, u64 gpa_start, u64 hpa_start, u64 size, u64 perms);


#endif