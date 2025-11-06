#include <linux/init.h>
#include <linux/module.h>
#include <linux/mm.h>
#include <linux/slab.h>
#include <linux/ioport.h>
#include <linux/gfp.h>
#include <linux/page-flags.h>
#include <linux/panic.h>
#include <linux/printk.h>

#include <asm/io.h>
#include <asm/page.h>
#include <asm/processor.h>
#include <asm/special_insns.h>
#include <asm/irqflags.h>

#include "asm/fpu/xcr.h"
#include "asm/msr.h"
#include "asm/page_64.h"
#include "linux/vmalloc.h"
#include "out/payload.h"
#include "svisor/include/handover.h"

#define PAYLOAD_VIRTUAL_ADDRESS 0x69000
#define PAYLOAD_CODE_SIZE       (1 * 1024 * 1024)
#define PAGETABLE_BUFFER_SIZE   (28 * 1024)

#define PTE_PRESENT  (1ULL << 0)
#define PTE_WRITE    (1ULL << 1)
#define PTE_USER     (1ULL << 2)
#define PTE_PS       (1ULL << 7)

#define PAGE_SHIFT_4K     12
#define ENTRIES_PER_TABLE 512
#define PT_LEVEL_SHIFT    9
#define SIZE_2MB          (2 * 1024 * 1024)

#define vaddr_to_pml4_idx(vaddr) (((vaddr) >> (PAGE_SHIFT_4K + 3 * PT_LEVEL_SHIFT)) & (ENTRIES_PER_TABLE - 1))
#define vaddr_to_pdpt_idx(vaddr) (((vaddr) >> (PAGE_SHIFT_4K + 2 * PT_LEVEL_SHIFT)) & (ENTRIES_PER_TABLE - 1))
#define vaddr_to_pd_idx(vaddr)   (((vaddr) >> (PAGE_SHIFT_4K + 1 * PT_LEVEL_SHIFT)) & (ENTRIES_PER_TABLE - 1))
#define vaddr_to_pt_idx(vaddr)   (((vaddr) >> (PAGE_SHIFT_4K + 0 * PT_LEVEL_SHIFT)) & (ENTRIES_PER_TABLE - 1))

static void *allocate_and_reserve_pages(size_t size)
{
    void *mem;
    struct page *p;
    size_t num_pages = size / PAGE_SIZE;
    int i;

    mem = alloc_pages_exact(size, GFP_KERNEL);
    if (!mem) {
        panic("Failed to allocate %zu bytes for hypervisor", size);
        return NULL;
    }

    for (i = 0; i < num_pages; i++) {
        p = virt_to_page(mem + (i * PAGE_SIZE));
        SetPageReserved(p);
    }

    return mem;
}

static void create_payload_page_tables(u64 virt_addr, u64 phys_addr, size_t size,
                                       void *table_buffer_virt, u64 table_buffer_phys)
{
    u64 *pml4, *pdpt, *pd, *pt_base;
    u64 pdpt_phys, pd_phys, pt_base_phys;
    size_t pml4_idx, pdpt_idx;
    int i;

    pml4 = (u64 *)table_buffer_virt;
    pdpt = pml4 + ENTRIES_PER_TABLE;
    pd   = pdpt + ENTRIES_PER_TABLE;
    pt_base = pd + ENTRIES_PER_TABLE;

    pdpt_phys = table_buffer_phys + PAGE_SIZE;
    pd_phys   = table_buffer_phys + 2 * PAGE_SIZE;
    pt_base_phys = table_buffer_phys + 3 * PAGE_SIZE;

    pml4_idx = vaddr_to_pml4_idx(virt_addr);
    pdpt_idx = vaddr_to_pdpt_idx(virt_addr);

    pml4[pml4_idx] = pdpt_phys | PTE_PRESENT | PTE_WRITE;
    pdpt[pdpt_idx] = pd_phys   | PTE_PRESENT | PTE_WRITE;

    for (i = 0; i < 4; ++i) {
        u64 current_2mb_chunk_virt = virt_addr + (i * SIZE_2MB);
        size_t pd_idx = vaddr_to_pd_idx(current_2mb_chunk_virt);
        u64 pt_phys = pt_base_phys + (i * PAGE_SIZE);
        
        pd[pd_idx] = pt_phys | PTE_PRESENT | PTE_WRITE;
    }

    const size_t num_pages = size / PAGE_SIZE;
    for (i = 0; i < num_pages; ++i) {
        u64 current_virt = virt_addr + (i * PAGE_SIZE);
        u64 current_phys = phys_addr + (i * PAGE_SIZE);

        size_t pt_selector = vaddr_to_pd_idx(current_virt) & 0x3;
        u64 *pt = pt_base + (pt_selector * ENTRIES_PER_TABLE);
        size_t pt_idx = vaddr_to_pt_idx(current_virt);

        pt[pt_idx] = current_phys | PTE_PRESENT | PTE_WRITE;
    }
}

static void build_physical_memory_map(struct resource *res, handover_t *handover)
{
    if (!res) {
        return;
    }

    if (res->flags & IORESOURCE_MEM) {
        int id = handover->phys_regions_num++;
        handover_memory_region_t *region = &handover->phys_regions[id];

        region->start = res->start;
        region->size = resource_size(res);
        
        if (strcmp(res->name, "System RAM") == 0) {
            region->flag = HDOV_MEM_REG_USABLE;
        } else {
            region->flag = HDOV_MEM_REG_RESERVED;
        }
    }

    if (res->sibling) {
        build_physical_memory_map(res->sibling, handover);
    }
}

static void add_os_used_region(handover_t *handover, u64 start, u64 size)
{
    u32 idx;

    if (size == 0) {
        return;
    }

    idx = handover->os_mem_regions_num;
    if (idx >= ARRAY_SIZE(handover->os_used_regions)) {
        panic("Exceeded os_used_regions capacity");
        return;
    }

    handover->os_used_regions[idx].start = start;
    handover->os_used_regions[idx].size = size;
    handover->os_used_regions[idx].flag = HDOV_MEM_REG_RESERVED;
    handover->os_mem_regions_num++;
}

// linux doesn't export these symbols :(
static struct pglist_data *_first_online_pgdat(void)
{
	return NODE_DATA(first_online_node);
}

static struct pglist_data *_next_online_pgdat(struct pglist_data *pgdat)
{
	int nid = next_online_node(pgdat->node_id);

	if (nid == MAX_NUMNODES)
		return NULL;
	return NODE_DATA(nid);
}

static struct zone *_next_zone(struct zone *zone)
{
	pg_data_t *pgdat = zone->zone_pgdat;

	if (zone < pgdat->node_zones + MAX_NR_ZONES - 1)
		zone++;
	else {
		pgdat = _next_online_pgdat(pgdat);
		if (pgdat)
			zone = pgdat->node_zones;
		else
			zone = NULL;
	}
	return zone;
}

#define for_each_populated_zone_(zone)		        \
	for (zone = (_first_online_pgdat())->node_zones; \
	     zone;					\
	     zone = _next_zone(zone))			\
		if (!populated_zone(zone))		\
			; /* do nothing */		\
		else

#define MAX_PFN (max)
static void find_os_used_memory_regions(handover_t *handover)
{
    struct zone *zone;

    unsigned long max = 0;

    for_each_populated_zone_(zone) {
        unsigned long end_pfn = zone_end_pfn(zone);
        if (end_pfn > max)
            max = end_pfn;
    }

    unsigned long *free_bitmap = vzalloc(BITS_TO_LONGS(MAX_PFN) * sizeof(long));

    if (!free_bitmap) {
        pr_err("Failed to allocate free_bitmap\n");
        return;
    }

    for_each_populated_zone_(zone) {
        unsigned long flags;
        unsigned int order;

        spin_lock_irqsave(&zone->lock, flags);

        for (order = 0; order < 11; ++order) {
            struct free_area *area = &zone->free_area[order];
            unsigned int migratetype;

            for (migratetype = 0; migratetype < MIGRATE_TYPES; ++migratetype) {
                struct list_head *list = &area->free_list[migratetype];
                struct page *page;

                list_for_each_entry(page, list, buddy_list) {
                    unsigned long free_pfn = page_to_pfn(page);
                    unsigned long npages = 1UL << order;

                    if (free_pfn < MAX_PFN) {
                        bitmap_set(free_bitmap, free_pfn, npages);
                    }
                }
            }
        }

        spin_unlock_irqrestore(&zone->lock, flags);
    }

    u64 start_pfn, end_pfn, pfn;

    for (unsigned i = 0; i < handover->phys_regions_num; ++i) {
        handover_memory_region_t *region = &handover->phys_regions[i];
        bool in_used_region = false;
        u64 current_region_start = 0;

        if (!(region->flag & HDOV_MEM_REG_USABLE))
            continue;

        start_pfn = PFN_DOWN(region->start);
        end_pfn = PFN_UP(region->start + region->size);

        for (pfn = start_pfn; pfn < end_pfn; ++pfn) {
            bool is_page_in_use = !test_bit(pfn, free_bitmap);

            if (is_page_in_use && !in_used_region) {
                in_used_region = true;
                current_region_start = PFN_PHYS(pfn);
            } else if (!is_page_in_use && in_used_region) {
                in_used_region = false;
                add_os_used_region(handover, current_region_start,
                                   PFN_PHYS(pfn) - current_region_start);
            }
        }

        if (in_used_region)
            add_os_used_region(handover, current_region_start,
                               (region->start + region->size) - current_region_start);
    }

    vfree(free_bitmap);
}


asm(
    ".global save_fps\n\t"
    ".type save_fps, @function\n\t"
    "save_fps:\n\t"
    "mov $0xFFFFFFFF, %rax\n\t"
    "mov $0xFFFFFFFF, %rdx\n\t"
    "xsaves64 (%rdi)\n\t"
    "ret\n\t"
);

void save_fps(u8 lol[2048]);
asm(
    ".globl save_context\n\t"
    ".type save_context, @function\n\t"
    "save_context:\n\t"
    
    "movq %rax, 0(%rdi)\n\t"      // offset 0
    "movq %rbx, 8(%rdi)\n\t"      // offset 8
    "movq %rcx, 16(%rdi)\n\t"     // offset 16
    "movq %rdx, 24(%rdi)\n\t"     // offset 24
    "movq %rsi, 32(%rdi)\n\t"     // offset 32
    "movq %rdi, 40(%rdi)\n\t"     // offset 40
    "movq %rbp, 48(%rdi)\n\t"     // offset 48
    "movq %r8,  56(%rdi)\n\t"     // offset 56
    "movq %r9,  64(%rdi)\n\t"     // offset 64
    "movq %r10, 72(%rdi)\n\t"     // offset 72
    "movq %r11, 80(%rdi)\n\t"     // offset 80
    "movq %r12, 88(%rdi)\n\t"     // offset 88
    "movq %r13, 96(%rdi)\n\t"     // offset 96
    "movq %r14, 104(%rdi)\n\t"    // offset 104
    "movq %r15, 112(%rdi)\n\t"    // offset 112

    "movq (%rsp), %rax\n\t"
    "movq %rax, 120(%rdi)\n\t"    // offset 120

    "leaq 8(%rsp), %rax\n\t"
    "movq %rax, 128(%rdi)\n\t"    // offset 128

    "pushfq\n\t"
    "popq %rax\n\t"
    "movq %rax, 136(%rdi)\n\t"    // offset 136

    "ret\n\t"
);

extern int save_context(struct momentary_state*);

// A 64-bit system descriptor (for TSS or LDT)
struct system_descriptor {
    u16 limit0;
    u16 base0;
    u8  base1;
    u8  type_attr;
    u8  limit1_attr1;
    u8  base2;
    u32 base3;
    u32 reserved;
} __attribute__((packed));

static u64 get_segment_base_from_gdt(u64 gdt_base, u16 selector)
{
    struct system_descriptor *desc;

    if (!selector)
        return 0;

    desc = (struct system_descriptor *)(gdt_base + (selector & ~0x7));

    return (u64)desc->base0 |
           ((u64)desc->base1 << 16) |
           ((u64)desc->base2 << 24) |
           ((u64)desc->base3 << 32);
}

#define MSR_EFER                        0xc0000080
#define MSR_FS_BASE                     0xc0000100
#define MSR_GS_BASE                     0xc0000101
#define MSR_IA32_SYSENTER_CS            0x00000174
#define MSR_IA32_SYSENTER_ESP           0x00000175
#define MSR_IA32_SYSENTER_EIP           0x00000176
#define MSR_IA32_DEBUGCTL               0x000001d9
#define MSR_IA32_PERF_GLOBAL_CTRL       0x0000038f
#define MSR_IA32_PAT                    0x00000277
#define MSR_IA32_XSS			0x00000da0
void capture_processor_state(vcpu_snapshot_t *snapshot);

void capture_processor_state(vcpu_snapshot_t *snapshot)
{
    u64 tmp_msr_val;
    u32 ar, limit;

    /* Control Registers */
    asm volatile("mov %%cr0, %0" : "=r"(snapshot->cr0));
    asm volatile("mov %%cr3, %0" : "=r"(snapshot->cr3));
    asm volatile("mov %%cr4, %0" : "=r"(snapshot->cr4));
    asm volatile("mov %%dr7, %0" : "=r"(snapshot->dr7));

    /* Descriptor Table Registers */
    asm volatile("sgdt %0" : "=m"(snapshot->gdtr));
    asm volatile("sidt %0" : "=m"(snapshot->idtr));

    /* Segment Registers: CS, SS, DS, ES */
    // In 64-bit mode, the base for these segments is always 0.
    asm volatile("mov %%cs, %0" : "=r"(snapshot->cs.selector));
    snapshot->cs.base = 0;
    asm volatile("lsl %1, %0" : "=r"(limit) : "r"(snapshot->cs.selector));
    snapshot->cs.limit = limit;
    asm volatile("lar %1, %0" : "=r"(ar) : "r"(snapshot->cs.selector));
    snapshot->cs.access_rights = (ar >> 8);

    asm volatile("mov %%ss, %0" : "=r"(snapshot->ss.selector));
    snapshot->ss.base = 0;
    asm volatile("lsl %1, %0" : "=r"(limit) : "r"(snapshot->ss.selector));
    snapshot->ss.limit = limit;
    asm volatile("lar %1, %0" : "=r"(ar) : "r"(snapshot->ss.selector));
    snapshot->ss.access_rights = (ar >> 8);

    asm volatile("mov %%ds, %0" : "=r"(snapshot->ds.selector));
    snapshot->ds.base = 0;
    asm volatile("lsl %1, %0" : "=r"(limit) : "r"(snapshot->ds.selector));
    snapshot->ds.limit = limit;
    asm volatile("lar %1, %0" : "=r"(ar) : "r"(snapshot->ds.selector));
    snapshot->ds.access_rights = (ar >> 8);

    asm volatile("mov %%es, %0" : "=r"(snapshot->es.selector));
    snapshot->es.base = 0;
    asm volatile("lsl %1, %0" : "=r"(limit) : "r"(snapshot->es.selector));
    snapshot->es.limit = limit;
    asm volatile("lar %1, %0" : "=r"(ar) : "r"(snapshot->es.selector));
    snapshot->es.access_rights = (ar >> 8);

    /* Segment Registers: FS, GS */
    // In 64-bit mode, FS and GS bases are read from MSRs.
    asm volatile("mov %%fs, %0" : "=r"(snapshot->fs.selector));
    rdmsrl(MSR_FS_BASE, snapshot->fs.base);
    asm volatile("lsl %1, %0" : "=r"(limit) : "r"(snapshot->fs.selector));
    snapshot->fs.limit = limit;
    asm volatile("lar %1, %0" : "=r"(ar) : "r"(snapshot->fs.selector));
    snapshot->fs.access_rights = (ar >> 8);

    asm volatile("mov %%gs, %0" : "=r"(snapshot->gs.selector));
    rdmsrl(MSR_GS_BASE, snapshot->gs.base);
    asm volatile("lsl %1, %0" : "=r"(limit) : "r"(snapshot->gs.selector));
    snapshot->gs.limit = limit;
    asm volatile("lar %1, %0" : "=r"(ar) : "r"(snapshot->gs.selector));
    snapshot->gs.access_rights = (ar >> 8);

    /* System Segment Registers: LDTR, TR */
    // The base address for these must be parsed from the GDT.
    asm volatile("sldt %0" : "=m"(snapshot->ldtr.selector));
    snapshot->ldtr.base = get_segment_base_from_gdt(snapshot->gdtr.base, snapshot->ldtr.selector);
    asm volatile("lsl %1, %0" : "=r"(limit) : "r"(snapshot->ldtr.selector));
    snapshot->ldtr.limit = limit;
    asm volatile("lar %1, %0" : "=r"(ar) : "r"(snapshot->ldtr.selector));
    snapshot->ldtr.access_rights = (ar >> 8);

    asm volatile("str %0" : "=m"(snapshot->tr.selector));
    snapshot->tr.base = get_segment_base_from_gdt(snapshot->gdtr.base, snapshot->tr.selector);
    asm volatile("lsl %1, %0" : "=r"(limit) : "r"(snapshot->tr.selector));
    snapshot->tr.limit = limit;
    asm volatile("lar %1, %0" : "=r"(ar) : "r"(snapshot->tr.selector));
    snapshot->tr.access_rights = (ar >> 8);

    rdmsrl(MSR_IA32_DEBUGCTL, snapshot->ia32_debugctl);
    rdmsrl(MSR_EFER, snapshot->ia32_efer);
    rdmsrl(MSR_IA32_PAT, snapshot->ia32_pat);

    rdmsrl(MSR_IA32_SYSENTER_ESP, snapshot->ia32_sysenter_esp);
    rdmsrl(MSR_IA32_SYSENTER_EIP, snapshot->ia32_sysenter_eip);
    
    rdmsrl(MSR_IA32_SYSENTER_CS, tmp_msr_val);
    snapshot->ia32_sysenter_cs = (u32)tmp_msr_val;

    snapshot->mstate.xcr0 = xgetbv(0);
    rdmsrl(MSR_IA32_XSS, snapshot->mstate.ia32_xss);

#define MSR_X2APIC_LVT_TIMER 0x832
#define MSR_X2APIC_TIMER_INIT_COUNT 0x838
#define MSR_X2APIC_TIMER_DIVIDE 0x83E

    rdmsrl(MSR_X2APIC_LVT_TIMER, snapshot->apic_lvt_timer); 
    rdmsrl(MSR_X2APIC_TIMER_INIT_COUNT, snapshot->apic_initial_count); 
    rdmsrl(0x839, snapshot->apic_current_count); 
    rdmsrl(MSR_X2APIC_TIMER_DIVIDE, snapshot->apic_divide_config); 
}

static int __init hypervisor_init(void)
{
    vcpu_snapshot_t *snapshot = kmalloc(sizeof(*snapshot), GFP_KERNEL);
    memset(snapshot, 0, sizeof(*snapshot));
    capture_processor_state(snapshot);
    if (save_context(&snapshot->mstate) == 69) {
        return 0;
    }
    snapshot->mstate.rax = 69;
    save_fps(snapshot->xsave_area);

    local_irq_disable();

    handover_t *handover;
    void *payload_code_buffer;
    u64 payload_code_phys;
    void *page_table_buffer;
    u64 page_table_phys;

    static_assert(PAYLOAD_CODE_SIZE % PAGE_SIZE == 0);

    handover = kmalloc(sizeof(*handover), GFP_KERNEL);
    if (!handover) {
        return -ENOMEM;
    }
    memset(handover, 0, sizeof(*handover));
    handover->snapshot = *snapshot;
    handover->code_size = payload_data_len;

    build_physical_memory_map(iomem_resource.child, handover);
    find_os_used_memory_regions(handover);

    payload_code_buffer = allocate_and_reserve_pages(PAYLOAD_CODE_SIZE);
    payload_code_phys = virt_to_phys(payload_code_buffer);
    handover->code_phys_addr = payload_code_phys;

    memset(payload_code_buffer, 0, PAYLOAD_CODE_SIZE);
    memcpy(payload_code_buffer, payload_data, payload_data_len);

    page_table_buffer = alloc_pages_exact(PAGETABLE_BUFFER_SIZE, GFP_KERNEL);
    if (!page_table_buffer) {
        free_pages_exact(payload_code_buffer, PAYLOAD_CODE_SIZE);
        kfree(handover);
        return -ENOMEM;
    }
    page_table_phys = virt_to_phys(page_table_buffer);
    
    memcpy(page_table_buffer, __va(read_cr3_pa()), PAGE_SIZE);

    create_payload_page_tables(PAYLOAD_VIRTUAL_ADDRESS, payload_code_phys,
                               PAYLOAD_CODE_SIZE, page_table_buffer,
                               page_table_phys);

    write_cr3(page_table_phys);

    typedef void (*svisor_entry_fn)(handover_t *handover);
    svisor_entry_fn entry = (svisor_entry_fn)PAYLOAD_VIRTUAL_ADDRESS;
    entry(handover);

    return 0;
}

static void __exit hypervisor_exit(void)
{
}

module_init(hypervisor_init);
module_exit(hypervisor_exit);
MODULE_LICENSE("GPL");
