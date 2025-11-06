#include <types.h>
#include <handover.h>
#include "amd64/cpu.h"
#include "amd64/dts.h"
#include "amd64/intrinsics.h"
#include "amd64/mem.h"
#include "amd64/vtx.h"
#include "bootstrap.h"
#include "heap.h"
#include "mreg.h"
#include "pmem.h"
#include "svisor.h"

#include <types.h>
#include <handover.h>
#include <bootstrap.h>
#include <mem.h>
#include <panic.h>
#include <string.h>

static u64 pmem_scratch_base;
static u64 pmem_scratch_offset;
static u64 pmem_scratch_size;

static page_t* early_phys_page_alloc() {
    if (pmem_scratch_offset + PAGE_SIZE > pmem_scratch_size) {
        panic("Out of memory for new page tables");
    }
    u64 paddr = pmem_scratch_base + pmem_scratch_offset;
    pmem_scratch_offset += PAGE_SIZE;
    return PHYS_TO_PAGE(paddr);
}

extern void init_switch_pt(u64 new_pt_phys, u64 new_stack, u64 ret_func, u64 ret_func_param);

typedef struct {
    handover_t handover;

    region_manager_t free_mem;
} internal_handover_t;

static void arch_handover_cont(internal_handover_t *int_handover) {
    memset(phys_pages, 0, sizeof(page_t) * phys_pages_num);

    region_manager_add(&int_handover->free_mem, pmem_scratch_base + pmem_scratch_offset, pmem_scratch_size - pmem_scratch_offset, 0);

    memory_region_t *reg;
    for_each_region(&int_handover->free_mem, reg) {
        u64 start = reg->start;
        long size = reg->size;
        long alignment_diff = start & 0xFFF;
        if (alignment_diff != 0) {
            start += 0x1000 - alignment_diff;
            size -= 0x1000 - alignment_diff;
        }
        long page_num = size / 0x1000;
        for (int i = 0; i < page_num; i++) {
            free_pages(PHYS_TO_PAGE(start + i * 0x1000), 0);
        }
    }

    init_descriptor_tables();

    handover_t *new_handover = kmalloc(sizeof(*new_handover));
    memcpy(new_handover, &int_handover->handover, sizeof(*new_handover));
    // we'll allow the internal handover to leak cuz im lazy

    svisor_second_handover(new_handover);
    panic("unreachable meow");
}

void arch_handover(handover_t *handover) {
    region_manager_t free_mem;
    region_manager_init(&free_mem);
    for (u32 i = 0; i < handover->phys_regions_num; i++) {
        if (handover->phys_regions[i].flag & HDOV_MEM_REG_USABLE) {
            region_manager_add(&free_mem, handover->phys_regions[i].start, handover->phys_regions[i].size, 0);
        }
    }

    region_manager_subtract(&free_mem, handover->code_phys_addr, CODE_SIZE);
    for (u32 i = 0; i < handover->os_mem_regions_num; i++) {
        region_manager_subtract(&free_mem, handover->os_used_regions[i].start, handover->os_used_regions[i].size);
    }

    const u64 SCRATCH_REQUIRED = 0x400000; // 4MB
    pmem_scratch_base = region_manager_find_first_fit(&free_mem, SCRATCH_REQUIRED, PAGE_SIZE);
    PANIC_IF(pmem_scratch_base == -1, "Could not find scratch space");
    region_manager_subtract(&free_mem, pmem_scratch_base, SCRATCH_REQUIRED);
    pmem_scratch_offset = 0;
    pmem_scratch_size = SCRATCH_REQUIRED;

    u64 new_pml4_phys = PAGE_TO_PFN(early_phys_page_alloc());
    pte_t *new_pml4_virt = (pte_t*)(PFN_TO_VIRT(new_pml4_phys));
    memset(new_pml4_virt, 0, PAGE_SIZE);

    page_table_builder_t builder = {
        .pml4_start = new_pml4_virt,
        .alloc = &early_phys_page_alloc
    };

    u64 max_phys_addr = 0;
    for (int i = 0; i < handover->phys_regions_num; i++) {
        if (handover->phys_regions[i].flag & HDOV_MEM_REG_USABLE) {
            max_phys_addr = handover->phys_regions[i].start + handover->phys_regions[i].size;
        }
    }
    
    max_phys_addr = (max_phys_addr + PAGE_SIZE_2M - 1) & ~(PAGE_SIZE_2M - 1);

    u64 flags = MEM_MAP_READABLE | MEM_MAP_WRITABLE | MEM_MAP_EXECUTABLE;
    pt_map_linear(&builder, (u64)PHYS_MEM_LINEAR_MAP, 0, max_phys_addr, flags);

    phys_pages_num = max_phys_addr / PAGE_SIZE;
    size_t phys_pages_array_size = phys_pages_num * sizeof(page_t);
    phys_pages_array_size = (phys_pages_array_size + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);

    u64 phys_pages_phys_base = pmem_scratch_base + pmem_scratch_offset;
    u64 num_pages_for_meta = phys_pages_array_size / PAGE_SIZE;
    for (u64 i = 0; i < num_pages_for_meta; i++) {
        early_phys_page_alloc();
    }

    pt_map_linear(&builder, (u64)phys_pages, phys_pages_phys_base, phys_pages_array_size, flags);

    pt_map_linear(&builder, CODE_VIRT_BASE, handover->code_phys_addr, (CODE_SIZE + 0xfff) & ~0xfff, flags);

    u64 num_pages_for_handover = ((sizeof(internal_handover_t) + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1)) / PAGE_SIZE;
    internal_handover_t *new_handover = PAGE_TO_VIRT(early_phys_page_alloc());
    for (u64 i = 0; i < num_pages_for_handover - 1; i++) {
        early_phys_page_alloc();
    }
    memcpy(&new_handover->handover, handover, sizeof(*handover));
    memcpy(&new_handover->free_mem, &free_mem, sizeof(free_mem));

    u64 stack;
    for (u64 i = 0; i < 1; i++) {
        stack = (u64) PAGE_TO_VIRT(early_phys_page_alloc());
        memset((void*) stack, 0, 0x1000);
    }
    stack += 0xff0;

    init_switch_pt(new_pml4_phys << 12, stack, (size_t) arch_handover_cont, (u64) new_handover);
}

static void first_sched(void *prev_rsp) {
    free_pages(VIRT_TO_PAGE(prev_rsp), 0);

    irq_enable();
    vm_layer_run_vm();
}

extern void *switch_to_asm_unsaved(cpu_context_t *to_ctx);
void arch_init_sched(virtual_machine_t *vm) {
    vm->vmm_ctx.rip = (u64) first_sched;
    switch_to_asm_unsaved(&vm->vmm_ctx);
}