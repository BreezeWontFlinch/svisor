#include "amd64/vtx.h"
#include "amd64/cpu.h"
#include "amd64/dts.h"
#include "amd64/ept.h"
#include "amd64/hardcoded.h"
#include "amd64/intrinsics.h"
#include "amd64/mem.h"
#include "bootstrap.h"
#include "heap.h"
#include "mem.h"
#include "handover.h"
#include "panic.h"
#include "pmem.h"
#include "svisor.h"
#include <string.h>
#include "vtx.h"

static void *vmxon_region;

void arch_init() {
    u64 cr0 = read_cr0();
    u64 cr0_fixed0 = read_msr(MSR_IA32_VMX_CR0_FIXED0);
    u64 cr0_fixed1 = read_msr(MSR_IA32_VMX_CR0_FIXED1);
    cr0 = ((cr0 | cr0_fixed0) & cr0_fixed1);
    write_cr0(cr0);
    u64 cr4 = read_cr4();
    u64 cr4_fixed0 = read_msr(MSR_IA32_VMX_CR4_FIXED0);
    u64 cr4_fixed1 = read_msr(MSR_IA32_VMX_CR4_FIXED1);
    cr4 = ((cr4 | cr4_fixed0) & cr4_fixed1) | CR4_VMXE | CR4_OSXSAVE;
    write_cr4(cr4);

    u64 feature_control = read_msr(MSR_IA32_FEATURE_CONTROL);
    PANIC_IF(!(feature_control & FEATURE_CONTROL_VMXON_ENABLED_OUTSIDE_SMX), "what");

    u32 rev_id = REVISION_ID(read_msr(MSR_IA32_VMX_BASIC));
    vmxon_region = PAGE_TO_VIRT(alloc_pages(0));
    *(u32*)vmxon_region = rev_id;

    int flags = vmxon(VIRT_TO_PHYS(vmxon_region));
    PANIC_IF(flags, "huh");

    ept_init();
    vm_exit_handlers_init();
    apic_timer_init();
}

static void ident_map_noncritical_regions(virtual_machine_t *vm, u64 addr, u64 size, u32 flags,
    u8 critical_region_num, u64 critical_regions[critical_region_num][2]) {
    u64 current_gpa = addr;

    while (current_gpa < addr + size) {
        u64 chunk_end = addr + size;

        for (int i = 0; i < critical_region_num; i++) {
            if (current_gpa < critical_regions[i][0]) {
                chunk_end = (chunk_end < critical_regions[i][0]) ? chunk_end : critical_regions[i][0];
            } else if (current_gpa < critical_regions[i][1]) {
                current_gpa = critical_regions[i][1];
                chunk_end = current_gpa;
                continue;
            }
        }

        if (chunk_end > current_gpa) {
            u64 size_to_map = chunk_end - current_gpa;
            vm_layer_map(vm, current_gpa, current_gpa, size_to_map, flags);
        }

        current_gpa = chunk_end;
    }
}

void arch_populate_victim_context(virtual_machine_t *vm, handover_t *handover) {
    vcpu_snapshot_t *snapshot = &handover->snapshot;
    vm_layer_apply_snapshot(vm, snapshot);

    u32 flags = MEM_MAP_READABLE | MEM_MAP_WRITABLE | MEM_MAP_EXECUTABLE;

    u64 hv_phys_start = handover->code_phys_addr & ~(PAGE_SIZE - 1);
    u64 hv_phys_end = (handover->code_phys_addr + CODE_SIZE + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
    #define CRITICAL_REG_NUM 2
    u64 critical_regions[CRITICAL_REG_NUM][2] = {
            { hv_phys_start, hv_phys_end },
            { FLAG_MMIO_ADDR_START, FLAG_MMIO_ADDR_END },
        };

    for (int i = 0; i < handover->phys_regions_num; i++) {
        handover_memory_region_t reg = handover->phys_regions[i];

        if (reg.flag & HDOV_MEM_REG_RESERVED) {
            u64 addr = reg.start & ~0xfff;
            u64 size = (reg.size + 0xfff) & ~0xfff;
            ident_map_noncritical_regions(vm, addr, size, flags, CRITICAL_REG_NUM, critical_regions);
        }
    }

    for (int i = 0; i < handover->os_mem_regions_num; i++) {
        handover_memory_region_t reg = handover->os_used_regions[i];

        ident_map_noncritical_regions(vm, reg.start, reg.size, flags, CRITICAL_REG_NUM, critical_regions);
    }

    load_with_victim_exit_handlers(vm);

    u64 lvt_timer = snapshot->apic_lvt_timer;
    u8 vector = lvt_timer & 0xFF;
    bool is_periodic = (lvt_timer & APIC_TIMER_PERIODIC) != 0;
    bool is_masked = (lvt_timer & (1 << 16)) != 0;
    bool is_tsc_deadline = (lvt_timer & (1 << 18)) != 0;

    if (!is_masked && vector != 0) {
        vm->vm_layer_private.virtual_apic_timer_vector = vector;
        vm->vm_layer_private.virtual_apic_timer_is_periodic = is_periodic;
        vm->vm_layer_private.virtual_apic_timer_is_tsc_deadline = is_tsc_deadline;
        vm->vm_layer_private.virtual_apic_timer_initial_count = snapshot->apic_initial_count;

        vmwrite(VMX_PREEMPTION_TIMER_VALUE, TIMER_INTERVAL);
    } else {
        vm->vm_layer_private.virtual_apic_timer_vector = 0;
    }
}

extern void restore_and_vmlaunch(vcpu_state_t *vcpu);
extern void restore_and_vmresume(vcpu_state_t *vcpu);
void vm_layer_run_vm() {
    virtual_machine_t *vm = curr_vm();
    irq_disable();
    vmptrld(VIRT_TO_PHYS(vm->vm_layer_private.vmcs_virt));

    if (vm->vm_layer_private.to_be_resumed) {
        restore_and_vmresume(&vm->vcpu_state);
    } else {
        vm->vm_layer_private.to_be_resumed = true;

        restore_and_vmlaunch(&vm->vcpu_state);
    }

    panic("what");
}