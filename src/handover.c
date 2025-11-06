#include <bootstrap.h>
#include <mem.h>
#include "heap.h"
#include "mreg.h"
#include <handover.h>
#include <svisor.h>

void svisor_handover(handover_t *handover) {
    arch_handover(handover);
}

/* executed after arch_handover sets up the memory map and initialises the buddy allocator 
   irq is turned off */
void svisor_second_handover(handover_t *handover) {
    mem_regs_num = handover->phys_regions_num;
    mem_regs = kmalloc(mem_regs_num * sizeof(memory_region_t));

    for (int i = 0; i < mem_regs_num; i++) {
        memory_region_t reg;
        handover_memory_region_t src = handover->phys_regions[i];

        reg.flag = src.flag;
        reg.start = src.start;
        reg.size = src.size;

        mem_regs[i] = reg;
    }

    svisor_init();

    virtual_machine_t *victim = svisor_new_vm();
    arch_populate_victim_context(victim, handover);
    kfree(handover);

    svisor_activate_vm(victim);
    arch_init_sched(victim);
}