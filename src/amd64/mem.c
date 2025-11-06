#include "amd64/ept.h"
#include "amd64/mem.h"
#include "mem.h"
#include "panic.h"
#include "string.h"

// for ptes
static const page_table_format_t standard_pt_format = {
    .is_present = pte_is_present,
    .is_huge = pte_is_huge,
    .get_address = pte_get_address,
};

static u64 pte_make_table_entry(u64 table_phys_addr) {
    return table_phys_addr | PTE_PRESENT | PTE_WRITABLE | PTE_USER;
}
static u64 pte_make_leaf_entry(u64 target_phys_addr, u64 perms, bool is_huge) {
    u64 flags = PTE_PRESENT | PTE_GLOBAL;
    if (perms & MEM_MAP_WRITABLE) flags |= PTE_WRITABLE;
    if (!(perms & MEM_MAP_EXECUTABLE)) flags |= PTE_NO_EXECUTE;
    if (is_huge) flags |= PTE_HUGE_PAGE;
    return target_phys_addr | flags;
}
static const page_table_builder_ops_t pte_builder_ops = {
    .make_table_entry = pte_make_table_entry,
    .make_leaf_entry = pte_make_leaf_entry,
};

// for epts
static const page_table_format_t ept_format = {
    .is_present = epte_is_present,
    .is_huge = epte_is_huge,
    .get_address = epte_get_address,
};

static u64 epte_make_table_entry(u64 table_phys_addr) {
    return table_phys_addr | EPT_READ | EPT_WRITE | EPT_EXECUTE;
}
static u64 epte_make_leaf_entry(u64 target_phys_addr, u64 perms, bool is_huge) {
    u64 flags = 0;
    if (perms & MEM_MAP_READABLE) flags |= EPT_READ;
    if (perms & MEM_MAP_WRITABLE) flags |= EPT_WRITE;
    if (perms & MEM_MAP_EXECUTABLE) flags |= EPT_EXECUTE;
    if (is_huge) flags |= EPT_HUGE_PAGE;
    return target_phys_addr | flags;
}
static const page_table_builder_ops_t ept_builder_ops = {
    .make_table_entry = epte_make_table_entry,
    .make_leaf_entry = epte_make_leaf_entry,
};

static u64* generic_get_next_level(page_table_builder_t *builder,
                                   const page_table_format_t *format,
                                   const page_table_builder_ops_t *ops,
                                   u64 *entry) {
    if (format->is_present(*entry)) {
        if (format->is_huge(*entry)) {
            panic("Attempted to map a sub-page of a huge page");
        }
        u64 table_phys = format->get_address(*entry);
        return (u64*)PHYS_TO_VIRT(table_phys);
    }

    page_t *new_table_page = builder->alloc();
    PANIC_IF(!new_table_page, "Failed to allocate page for page table");

    u64* new_table_virt = PAGE_TO_VIRT(new_table_page);
    memset(new_table_virt, 0, PAGE_SIZE);

    *entry = ops->make_table_entry(PAGE_TO_PHYS(new_table_page));

    return new_table_virt;
}

void generic_builder_map_linear(page_table_builder_t *builder,
                                const page_table_format_t *format,
                                const page_table_builder_ops_t *ops,
                                u64 virt_start, u64 phys_start, u64 size, u64 perms) {
    u64 virt_end = virt_start + size;
    u64 current_virt = virt_start;
    u64 current_phys = phys_start;

    while (current_virt < virt_end) {
        u64 remaining_size = virt_end - current_virt;

        u64 pml4_idx = (current_virt >> VA_PML4_INDEX_SHIFT) & VA_INDEX_MASK;
        u64 *pdpt_table = generic_get_next_level(builder, format, ops, &builder->pml4_start[pml4_idx]);

        u64 pdpt_idx = (current_virt >> VA_PDPT_INDEX_SHIFT) & VA_INDEX_MASK;
        if ((current_virt % PAGE_SIZE_1G) == 0 && (current_phys % PAGE_SIZE_1G) == 0 && remaining_size >= PAGE_SIZE_1G) {
            pdpt_table[pdpt_idx] = ops->make_leaf_entry(current_phys, perms, true);
            current_virt += PAGE_SIZE_1G;
            current_phys += PAGE_SIZE_1G;
            continue;
        }

        u64 *pd_table = generic_get_next_level(builder, format, ops, &pdpt_table[pdpt_idx]);
        u64 pd_idx = (current_virt >> VA_PD_INDEX_SHIFT) & VA_INDEX_MASK;
        if ((current_virt % PAGE_SIZE_2M) == 0 && (current_phys % PAGE_SIZE_2M) == 0 && remaining_size >= PAGE_SIZE_2M) {
            pd_table[pd_idx] = ops->make_leaf_entry(current_phys, perms, true);
            current_virt += PAGE_SIZE_2M;
            current_phys += PAGE_SIZE_2M;
            continue;
        }

        u64 *pt_table = generic_get_next_level(builder, format, ops, &pd_table[pd_idx]);
        u64 pt_idx = (current_virt >> VA_PT_INDEX_SHIFT) & VA_INDEX_MASK;
        pt_table[pt_idx] = ops->make_leaf_entry(current_phys, perms, false);
        current_virt += PAGE_SIZE_4K;
        current_phys += PAGE_SIZE_4K;
    }
}

static bool generic_walk(const page_table_format_t *format, const address_space_t *space,
                         u64 top_level_table_base, u64 addr_to_translate, u64 *out_phys_addr) {
    u64 current_table_base = top_level_table_base;

    // Level 4
    u64 pml4_idx = (addr_to_translate >> VA_PML4_INDEX_SHIFT) & VA_INDEX_MASK;
    u64 *pml4_hva = space->map_table(space->context, current_table_base);
    if (!pml4_hva) return false;
    u64 pml4e = pml4_hva[pml4_idx];
    if (!format->is_present(pml4e)) return false;
    current_table_base = format->get_address(pml4e);

    // Level 3
    u64 pdpt_idx = (addr_to_translate >> VA_PDPT_INDEX_SHIFT) & VA_INDEX_MASK;
    u64 *pdpt_hva = space->map_table(space->context, current_table_base);
    if (!pdpt_hva) return false;
    u64 pdpte = pdpt_hva[pdpt_idx];
    if (!format->is_present(pdpte)) return false;
    if (format->is_huge(pdpte)) {
        *out_phys_addr = format->get_address(pdpte) + (addr_to_translate & (PAGE_SIZE_1G - 1));
        return true;
    }
    current_table_base = format->get_address(pdpte);

    // Level 2
    u64 pd_idx = (addr_to_translate >> VA_PD_INDEX_SHIFT) & VA_INDEX_MASK;
    u64 *pd_hva = space->map_table(space->context, current_table_base);
    if (!pd_hva) return false;
    u64 pde = pd_hva[pd_idx];
    if (!format->is_present(pde)) return false;
    if (format->is_huge(pde)) {
        *out_phys_addr = format->get_address(pde) + (addr_to_translate & (PAGE_SIZE_2M - 1));
        return true;
    }
    current_table_base = format->get_address(pde);

    // Level 1
    u64 pt_idx = (addr_to_translate >> VA_PT_INDEX_SHIFT) & VA_INDEX_MASK;
    u64 *pt_hva = space->map_table(space->context, current_table_base);
    if (!pt_hva) return false;
    u64 pte = pt_hva[pt_idx];
    if (!format->is_present(pte)) return false;

    *out_phys_addr = format->get_address(pte) + (addr_to_translate & (PAGE_SIZE_4K - 1));
    return true;
}

static u64* host_map_table(void *context, u64 table_hpa) {
    (void)context; // unused
    return PHYS_TO_VIRT(table_hpa);
}

static u64* guest_map_table(void *context, u64 table_gpa) {
    u64 eptp = *(u64*)context;
    u64 table_hpa;
    if (!translate_gpa_to_hpa(eptp, table_gpa, &table_hpa)) {
        return NULL;
    }
    return PHYS_TO_VIRT(table_hpa);
}

bool translate_va_to_pa(u64 pml4_hpa, u64 va, u64 *out_pa) {
    address_space_t host_space = { .context = NULL, .map_table = host_map_table };
    u64 pml4_base_hpa = pml4_hpa & PTE_ADDR_MASK;
    return generic_walk(&standard_pt_format, &host_space, pml4_base_hpa, va, out_pa);
}

bool translate_gpa_to_hpa(u64 eptp, u64 gpa, u64 *out_hpa) {
    address_space_t host_space = { .context = NULL, .map_table = host_map_table };
    u64 epml4_base_hpa = eptp & EPT_ADDR_MASK;
    return generic_walk(&ept_format, &host_space, epml4_base_hpa, gpa, out_hpa);
}

bool translate_gva_to_hpa(u64 guest_cr3, u64 eptp, u64 gva, u64 *out_hpa) {
    // gva -> gpa
    // what's your gpa this year? no jk i didn't mean to ask
    address_space_t guest_space = { .context = &eptp, .map_table = guest_map_table };
    u64 guest_pml4_gpa = guest_cr3 & PTE_ADDR_MASK;
    u64 target_gpa;

    if (!generic_walk(&standard_pt_format, &guest_space, guest_pml4_gpa, gva, &target_gpa)) {
        return false;
    }

    // gpa -> hpa
    return translate_gpa_to_hpa(eptp, target_gpa, out_hpa);
}

void pt_map_linear(page_table_builder_t *builder, u64 virt_start, u64 phys_start, u64 size, u64 perms) {
    generic_builder_map_linear(builder, &standard_pt_format, &pte_builder_ops, virt_start, phys_start, size, perms);
}

void ept_map_linear(page_table_builder_t *builder, u64 gpa_start, u64 hpa_start, u64 size, u64 perms) {
    generic_builder_map_linear(builder, &ept_format, &ept_builder_ops, gpa_start, hpa_start, size, perms);
}