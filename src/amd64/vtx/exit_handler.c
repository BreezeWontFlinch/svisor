
#include "amd64/cpu.h"
#include "amd64/intrinsics.h"
#include "amd64/vtx.h"
#include "mem.h"
#include "panic.h"
#include "scall.h"
#include "svisor.h"
#include "types.h"
#include "vtx.h"
#include <string.h>

static inline void advance_guest_rip(void) {
    irq_status_t old_irq;
    store_irq_and_vmptrld(old_irq, VIRT_TO_PHYS(curr_vm()->vm_layer_private.vmcs_virt));
    u64 guest_rip = vmread(GUEST_RIP);
    u64 exit_inst_len = vmread(VM_EXIT_INST_LEN);
    vmwrite(GUEST_RIP, guest_rip + exit_inst_len);
    irq_restore(old_irq);
}

static int find_highest_pending_interrupt(virtual_machine_t *vm) {
    for (int index = 3; index >= 0; --index) {
        if (vm->vm_layer_private.pending_interrupts[index] != 0) {
            int bit = 63 - __builtin_clzll(vm->vm_layer_private.pending_interrupts[index]);
            return (index * 64) + bit;
        }
    }
    return -1;
}

static void prepare_interrupt_injection(u8 vector, u8 int_type, u64 exception_err_code) {
    u32 interruption_info = 0;

    // Bit 31: Valid
    interruption_info |= (1 << 31);
    interruption_info |= int_type << 8;
    interruption_info |= vector;

    vmwrite(VM_ENTRY_INTR_INFO_FIELD, interruption_info);
    vmwrite(VM_ENTRY_EXCEPTION_ERR_CODE_FIELD, exception_err_code);
    if (vector != 0 && vector == curr_vm()->vm_layer_private.virtual_apic_timer_vector) {
        curr_vm()->vm_layer_private.eoi_to_be_blocked++;
        curr_vm()->vm_layer_private.virtual_apic_timer_to_be_injected = false;
    }
}

static void clear_pending_interrupt(virtual_machine_t *vm, u8 vector) {
    int index = vector / 64;
    int bit = vector % 64;
    vm->vm_layer_private.pending_interrupts[index] &= ~(1ULL << bit);
}

static bool handle_command(virtual_machine_t *vm) {
    if (vm->vcpu_state.rdx != 0x11451469420 ||
        vm->vcpu_state.rcx != 0xC1a110C1a110) {  // Ciallo ～(∠・ω< )⌒★!
        return false; // nope, you out
    }

    vm_command_t cmd;

    if (!vm_layer_copy_from_vm(vm, &cmd, (vm_addr_t) { .type = VM_ADDR_VIRT, vm->vcpu_state.rax }, sizeof(cmd))) {
        return true;
    }

    u32 val = svisor_cmd_from_vm(vm, &cmd);
    if (val != SVISOR_CMD_RET_NO_VAL) {
        vm->vcpu_state.rax = val;
    }

    PANIC_IF(vmptrld(VIRT_TO_PHYS(vm->vm_layer_private.vmcs_virt)), "");

    return true;
}

static void handle_unhandled_exit(virtual_machine_t *vm) {
    volatile u64 reason = vmread(VM_EXIT_REASON);

    panic("Unhandled VM Exit");
}

static void handle_cpuid(virtual_machine_t *vm) {
    u32 eax_in = (u32)vm->vcpu_state.rax;
    u32 ecx_in = (u32)vm->vcpu_state.rcx;

    cpuid(&eax_in, (u32*)&vm->vcpu_state.rbx, &ecx_in, (u32*)&vm->vcpu_state.rdx);

    switch ((u32)vm->vcpu_state.rax) {
        case 0x1:
            ecx_in &= ~(1 << 31); // Hide hypervisor presence from guest
            break;
        case 0x40000000: // Hypervisor CPUID Leaf Range
            eax_in = 0x40000000; // Max leaf
            vm->vcpu_state.rbx = 0;
            vm->vcpu_state.rcx = 0;
            vm->vcpu_state.rdx = 0;
            break;
    }

    vm->vcpu_state.rax = eax_in;
    vm->vcpu_state.rcx = ecx_in;

    advance_guest_rip();
}

static void handle_ept_violation(virtual_machine_t *vm) {
    u64 faulting_gpa = vmread(GUEST_PHYSICAL_ADDRESS);
    u64 aligned_gpa = faulting_gpa & ~(PAGE_SIZE - 1);

    page_t* new_hpa_page = alloc_pages(0);
    if (!new_hpa_page) {
        panic("Svisor out of memory handling EPT violation");
    }
    u64 new_hpa = PAGE_TO_PHYS(new_hpa_page);
    memset(PHYS_TO_VIRT(new_hpa), 0, 0x1000);

    u32 perms = MEM_MAP_READABLE | MEM_MAP_WRITABLE | MEM_MAP_EXECUTABLE;
    vm_layer_map(vm, aligned_gpa, new_hpa, PAGE_SIZE, perms);
}

static void handle_preemption_timer(virtual_machine_t *vm) {
    irq_status_t old_irq;
    store_irq_and_vmptrld(old_irq, VIRT_TO_PHYS(vm->vm_layer_private.vmcs_virt));

    // although not working quite properly, at least it does allow guest to move on
    if (vm->vm_layer_private.virtual_apic_timer_vector == 0) {
        vmwrite(VMX_PREEMPTION_TIMER_VALUE, -1ULL);
        irq_restore(old_irq);
        return;
    }

    if (!vm->vm_layer_private.eoi_to_be_blocked && !vm->vm_layer_private.virtual_apic_timer_to_be_injected) {
        u8 vector = vm->vm_layer_private.virtual_apic_timer_vector;
        int index = vector / 64;
        int bit = vector % 64;
        vm->vm_layer_private.pending_interrupts[index] |= (1ULL << bit);

        u32 proc_controls = vmread(PROC_BASED_VM_EXEC_CONTROLS);
        vmwrite(PROC_BASED_VM_EXEC_CONTROLS, proc_controls | PROC_INTERRUPT_WINDOW_EXITING);

        vm->vm_layer_private.virtual_apic_timer_to_be_injected = true;
    }

    if (vm->vm_layer_private.virtual_apic_timer_is_periodic &&
        !vm->vm_layer_private.virtual_apic_timer_is_tsc_deadline) {
        vmwrite(VMX_PREEMPTION_TIMER_VALUE, vm->vm_layer_private.virtual_apic_timer_initial_count);
    } else {
        vmwrite(VMX_PREEMPTION_TIMER_VALUE, TIMER_INTERVAL);
    }

    irq_restore(old_irq);
}

static void handle_rdtsc(virtual_machine_t *vm) {
    u32 low, high;
    asm volatile("rdtsc" : "=a"(low), "=d"(high));
    vm->vcpu_state.rax = low;
    vm->vcpu_state.rdx = high;
    advance_guest_rip();
}

static void handle_rdtscp(virtual_machine_t *vm) {
    u32 low, high, aux;
    asm volatile("rdtscp" : "=a"(low), "=d"(high), "=c"(aux));
    vm->vcpu_state.rax = low;
    vm->vcpu_state.rdx = high;
    vm->vcpu_state.rcx = aux;
    advance_guest_rip();
}

static void handle_pause(virtual_machine_t *vm) {
    advance_guest_rip();
}

static void handle_msr_read(virtual_machine_t *vm) {
    u32 msr = (u32)vm->vcpu_state.rcx;
    u64 value = 0;

    vm->vcpu_state.rax = value & 0xFFFFFFFF;
    vm->vcpu_state.rdx = value >> 32;

    advance_guest_rip();
}

static void handle_msr_write(virtual_machine_t *vm) {
    irq_status_t old_irq;
    store_irq_and_vmptrld(old_irq, VIRT_TO_PHYS(vm->vm_layer_private.vmcs_virt));
    u32 msr = (u32)vm->vcpu_state.rcx;
    u64 value = (vm->vcpu_state.rdx << 32) | vm->vcpu_state.rax;

    switch (msr) {
        case MSR_X2APIC_LVT_TIMER: {
            vm->vm_layer_private.virtual_apic_timer_vector = value & 0xFF;
            vm->vm_layer_private.virtual_apic_timer_is_periodic = (value & APIC_TIMER_PERIODIC) != 0;
            break;
        }

        case MSR_X2APIC_TIMER_INIT_COUNT: {
            u32 count = (u32)value;
            if (count > 0) {
                vm->vm_layer_private.virtual_apic_timer_initial_count = count;
                vm->vm_layer_private.virtual_apic_timer_is_tsc_deadline = false;
                vmwrite(VMX_PREEMPTION_TIMER_VALUE, count);
            } else {
                vm->vm_layer_private.virtual_apic_timer_vector = 0;
                vmwrite(VMX_PREEMPTION_TIMER_VALUE, -1ULL);
            }
            break;
        }

        case MSR_X2APIC_TIMER_DIVIDE: {
            break;
        }

        case MSR_X2APIC_EOI: {
            if (vm->vm_layer_private.eoi_to_be_blocked) {
                vm->vm_layer_private.eoi_to_be_blocked--;
            } else {
                write_msr(msr, value);
            }
            break;
        }

        case MSR_TSC_DEADLINE: {
            if (value == 0) {
                vm->vm_layer_private.virtual_apic_timer_vector = 0;
                vmwrite(VMX_PREEMPTION_TIMER_VALUE, -1ULL);
            } else {
                vm->vm_layer_private.virtual_apic_timer_is_tsc_deadline = true;

                u64 target_tsc = value;
                u64 current_tsc = rdtsc();

                if (target_tsc <= current_tsc) {
                    vmwrite(VMX_PREEMPTION_TIMER_VALUE, 1);
                } else {
                    vmwrite(VMX_PREEMPTION_TIMER_VALUE, TIMER_INTERVAL);
                }
            }
            break;
        }
        default:
        
            break;
    }

    advance_guest_rip();
    irq_restore(old_irq);
}

static void timer_int() {
    write_msr(MSR_X2APIC_EOI, 0);

    virtual_machine_t *next_vm = svisor_sched();
    if (next_vm != curr_vm()) {
        context_switch_to(next_vm);

        vmptrld(VIRT_TO_PHYS(curr_vm()->vm_layer_private.vmcs_virt));
    }
}

static void handle_external_interrupt(virtual_machine_t *vm) {
    irq_status_t old_irq;
    store_irq_and_vmptrld(old_irq, VIRT_TO_PHYS(vm->vm_layer_private.vmcs_virt));
    u32 int_info = vmread(VM_EXIT_INT_INFO);
    u8 vector = int_info & 0xFF;

    if (vector == APIC_TIMER_VECTOR) {
        timer_int();
        irq_restore(old_irq);
        return;
    }

    int index = vector / 64;
    int bit = vector % 64;
    vm->vm_layer_private.pending_interrupts[index] |= (1ULL << bit);

    u64 guest_rflags = vmread(GUEST_RFLAGS);
    if (guest_rflags & (1 << 9)) { // If guest interrupts are enabled (RFLAGS.IF)
        int vector_to_inject = find_highest_pending_interrupt(vm);
        if (vector_to_inject != -1) {
            clear_pending_interrupt(vm, (u8)vector_to_inject);
            prepare_interrupt_injection((u8)vector_to_inject, 0, 0); // Type 0: Ext. Interrupt
        }
    } else {
        u32 proc_controls = vmread(PROC_BASED_VM_EXEC_CONTROLS);
        vmwrite(PROC_BASED_VM_EXEC_CONTROLS, proc_controls | PROC_INTERRUPT_WINDOW_EXITING);
    }
    irq_restore(old_irq);
}

static void handle_external_interrupt_non_victim(virtual_machine_t *vm) {
    irq_status_t old_irq;
    store_irq_and_vmptrld(old_irq, VIRT_TO_PHYS(vm->vm_layer_private.vmcs_virt));
    u32 int_info = vmread(VM_EXIT_INT_INFO);
    u8 vector = int_info & 0xFF;

    if (vector == APIC_TIMER_VECTOR) {
        timer_int();
        irq_restore(old_irq);
        return;
    }

    int index = vector / 64;
    int bit = vector % 64;
    virtual_machine_t *victim_vm = svisor_get_vm_by_id(0);
    victim_vm->vm_layer_private.pending_interrupts[index] |= (1ULL << bit);

    vmptrld(VIRT_TO_PHYS(victim_vm->vm_layer_private.vmcs_virt));
    u32 proc_controls = vmread(PROC_BASED_VM_EXEC_CONTROLS);
    vmwrite(PROC_BASED_VM_EXEC_CONTROLS, proc_controls | PROC_INTERRUPT_WINDOW_EXITING);
    vmptrld(VIRT_TO_PHYS(vm->vm_layer_private.vmcs_virt));
    irq_restore(old_irq);
}

static void handle_interrupt_window(virtual_machine_t *vm) {
    irq_status_t old_irq;
    int vector_to_inject = find_highest_pending_interrupt(vm);
    if (vector_to_inject != -1) {
        clear_pending_interrupt(vm, (u8)vector_to_inject);

        store_irq_and_vmptrld(old_irq, VIRT_TO_PHYS(vm->vm_layer_private.vmcs_virt));
        prepare_interrupt_injection((u8)vector_to_inject, 0, 0);

        if (!(vm->vm_layer_private.pending_interrupts[0] || vm->vm_layer_private.pending_interrupts[1] ||
              vm->vm_layer_private.pending_interrupts[2] || vm->vm_layer_private.pending_interrupts[3])) {
            u32 proc_controls = vmread(PROC_BASED_VM_EXEC_CONTROLS);
            vmwrite(PROC_BASED_VM_EXEC_CONTROLS, proc_controls & ~PROC_INTERRUPT_WINDOW_EXITING);
        }
    } else {
        store_irq_and_vmptrld(old_irq, VIRT_TO_PHYS(vm->vm_layer_private.vmcs_virt));
        u32 proc_controls = vmread(PROC_BASED_VM_EXEC_CONTROLS);
        vmwrite(PROC_BASED_VM_EXEC_CONTROLS, proc_controls & ~PROC_INTERRUPT_WINDOW_EXITING);
    }
    irq_restore(old_irq);
}

static void handle_io_instruction(virtual_machine_t *vm) {
    volatile int io = vmread(VM_EXIT_QUALIFICATION);
    panic("no you are not granted access to anything else");
}

static void handle_exception_nmi(virtual_machine_t *vm) {
    irq_status_t old_irq;
    store_irq_and_vmptrld(old_irq, VIRT_TO_PHYS(vm->vm_layer_private.vmcs_virt));
    u32 int_info = vmread(VM_EXIT_INT_INFO);
    u8 vector = int_info & 0xFF;
    u8 type = (int_info >> 8) & 0x7;

    if (vector == 6 && type == 3) {
        u64 guest_rip = vmread(GUEST_RIP);

        u32 instruction = 0;
        bool copied = vm_layer_copy_from_vm(vm, &instruction, (vm_addr_t){.type = VM_ADDR_VIRT, .val=guest_rip}, sizeof(instruction));

        vmwrite(GUEST_RIP, guest_rip + 4);
        irq_restore(old_irq); // an upcoming time-consuming task
        if (!(copied && instruction == 0x9ec80f0f && handle_command(vm))) {
            store_irq_and_vmptrld(old_irq, VIRT_TO_PHYS(vm->vm_layer_private.vmcs_virt));
            vmwrite(GUEST_RIP, guest_rip);
            prepare_interrupt_injection(6, 3, 0);
        }
    } else {
        panic("meow");
    }
    irq_restore(old_irq);
}

static exit_handler_table_t default_handler_tbl;
static exit_handler_table_t victim_exit_handler_tbl;

void vm_exit_handlers_init() {
    #define default_exit_handlers default_handler_tbl.handlers
    for (int i = 0; i < 256; i++) {
        default_exit_handlers[i] = handle_unhandled_exit;
    }

    default_exit_handlers[EXIT_REASON_EXCEPTION_NMI]                = handle_exception_nmi;
    default_exit_handlers[EXIT_REASON_EXTERNAL_INTERRUPT]           = handle_external_interrupt_non_victim;
    default_exit_handlers[EXIT_REASON_CPUID]                        = handle_cpuid;
    default_exit_handlers[EXIT_REASON_RDTSC]                        = handle_rdtsc;
    default_exit_handlers[EXIT_REASON_IO_INSTRUCTION]               = handle_io_instruction;
    default_exit_handlers[EXIT_REASON_MSR_READ]                     = handle_msr_read;
    default_exit_handlers[EXIT_REASON_MSR_WRITE]                    = handle_msr_write;
    default_exit_handlers[EXIT_REASON_PAUSE_INSTRUCTION]            = handle_pause;
    default_exit_handlers[EXIT_REASON_EPT_VIOLATION]                = handle_ept_violation;
    default_exit_handlers[EXIT_REASON_RDTSCP]                       = handle_rdtscp;
    default_exit_handlers[EXIT_REASON_VMX_PREEMPTION_TIMER_EXPIRED] = handle_preemption_timer;
    default_exit_handlers[EXIT_REASON_TPAUSE]                       = handle_pause;
    #undef default_exit_handlers

    #define victim_exit_handlers victim_exit_handler_tbl.handlers
    for (int i = 0; i < 256; i++) {
        victim_exit_handlers[i] = handle_unhandled_exit;
    }

    victim_exit_handlers[EXIT_REASON_EXCEPTION_NMI]                = handle_exception_nmi;
    victim_exit_handlers[EXIT_REASON_EXTERNAL_INTERRUPT]           = handle_external_interrupt;
    victim_exit_handlers[EXIT_REASON_INTR_WINDOW]                  = handle_interrupt_window;
    victim_exit_handlers[EXIT_REASON_CPUID]                        = handle_cpuid;
    victim_exit_handlers[EXIT_REASON_RDTSC]                        = handle_rdtsc;
    victim_exit_handlers[EXIT_REASON_IO_INSTRUCTION]               = handle_io_instruction;
    victim_exit_handlers[EXIT_REASON_MSR_READ]                     = handle_msr_read;
    victim_exit_handlers[EXIT_REASON_MSR_WRITE]                    = handle_msr_write;
    victim_exit_handlers[EXIT_REASON_PAUSE_INSTRUCTION]            = handle_pause;
    victim_exit_handlers[EXIT_REASON_EPT_VIOLATION]                = handle_ept_violation;
    victim_exit_handlers[EXIT_REASON_RDTSCP]                       = handle_rdtscp;
    victim_exit_handlers[EXIT_REASON_VMX_PREEMPTION_TIMER_EXPIRED] = handle_preemption_timer;
    victim_exit_handlers[EXIT_REASON_TPAUSE]                       = handle_pause;
    #undef victim_exit_handlers
}

void vm_exit_handler_c(virtual_machine_t *vm) {
    u32 exit_reason = vmread(VM_EXIT_REASON) & 0xFFFF;

    irq_enable();

    vm->vm_layer_private.eh_tbl->handlers[exit_reason](vm);

    vm_layer_run_vm();

    // unreachable
}

void load_with_default_exit_handlers(virtual_machine_t *vm) {
    vm->vm_layer_private.eh_tbl = &default_handler_tbl;
}

void load_with_victim_exit_handlers(virtual_machine_t *vm) {
    vm->vm_layer_private.eh_tbl = &victim_exit_handler_tbl;
}