#include "amd64/cpu.h"
#include "amd64/dts.h"
#include "amd64/ept.h"
#include "amd64/intrinsics.h"
#include "amd64/mem.h"
#include "heap.h"
#include "mem.h"
#include "pmem.h"
#include "types.h"
#include "amd64/vtx.h"
#include "svisor.h"
#include <string.h>
#include "vtx.h"

static inline void allow_common_io_ports(char *io_map_pages) {
    #define allow_io_port(port) io_map_pages[port / 8] &= ~(1 << (port % 8))

    allow_io_port(0x2f8); // COM2
    for (int i = 0x3f8; i <= 0x3ff; i++) { // serial
        allow_io_port(i);
    }
    allow_io_port(0x60);  // PS/2 Keyboard Data
    allow_io_port(0x64);  // PS/2 Keyboard Status/Command
    allow_io_port(0x70);  // CMOS/RTC Address
    allow_io_port(0x71);  // CMOS/RTC Data

    // --- 1. Essential Legacy Devices ---
    // PIC (Master + Slave)
    allow_io_port(0x20);
    allow_io_port(0x21);
    allow_io_port(0xA0);
    allow_io_port(0xA1);
    // PIT
    for (int port = 0x40; port <= 0x43; port++) {
        allow_io_port(port);
    }
    // System Control
    allow_io_port(0x61);
    allow_io_port(0x92); // Fast A20 gate
    allow_io_port(0xcf9); // PCI Reset

    // --- 2. Storage (IDE) ---
    // Primary IDE
    for (int port = 0x1F0; port <= 0x1F7; port++) {
        allow_io_port(port);
    }
    allow_io_port(0x3F6);
    // Secondary IDE
    for (int port = 0x170; port <= 0x177; port++) {
        allow_io_port(port);
    }
    allow_io_port(0x376);

    // no, why would i allow this?
    // // --- 3. System & Configuration (PCI) ---
    // for (int port = 0xCF8; port <= 0xCFF; port++) {
    //     allow_io_port(port);
    // }
}

static inline u64 get_gdt_base1(void)
{
	gdt_ptr_t gdt;
	__asm__ __volatile__("sgdt %[gdt]"
			     : /* output */ [gdt]"=m"(gdt));
	return gdt.base;
}

static inline u16 get_tr1(void)
{
	u16 tr;

	__asm__ __volatile__("str %[tr]"
			     : /* output */ [tr]"=rm"(tr));
	return tr;
}

struct desc64 {
	u16 limit0;
	u16 base0;
	unsigned base1:8, s:1, type:4, dpl:2, p:1;
	unsigned limit1:4, avl:1, l:1, db:1, g:1, base2:8;
	u32 base3;
	u32 zero1;
} __attribute__((packed));
static inline u64 get_desc64_base(const struct desc64 *desc)
{
	return ((u64)desc->base3 << 32) |
		(desc->base0 | ((desc->base1) << 16) | ((desc->base2) << 24));
}

static void vmx_write_control_field(u32 field, u32 true_msr, u32 desired_values) {
    u64 capabilities = read_msr(true_msr);
    u32 allowed_0 = (u32)capabilities;
    u32 allowed_1 = (u32)(capabilities >> 32);

    u32 final_values = desired_values;
    final_values |= allowed_0;
    final_values &= allowed_1;

    vmwrite(field, final_values);
}

void apply_controls_config(const vmcs_controls_config_t* config) {
    vmx_write_control_field(PIN_BASED_VM_EXEC_CONTROLS, MSR_IA32_VMX_TRUE_PINBASED_CTLS, config->pin_based_ctls);
    vmx_write_control_field(PROC_BASED_VM_EXEC_CONTROLS, MSR_IA32_VMX_TRUE_PROCBASED_CTLS, config->proc_based_ctls);
    vmx_write_control_field(PROC2_BASED_VM_EXEC_CONTROLS, MSR_IA32_VMX_PROCBASED_CTLS2, config->secondary_proc_based_ctls);
    vmx_write_control_field(VM_EXIT_CONTROLS, MSR_IA32_VMX_TRUE_EXIT_CTLS, config->exit_ctls);
    vmx_write_control_field(VM_ENTRY_CONTROLS, MSR_IA32_VMX_TRUE_ENTRY_CTLS, config->entry_ctls);
    vmwrite(EXCEPTION_BITMAP, config->exception_bitmap);
}

void apply_host_state_config(const vmcs_host_state_config_t *config) {
    // Control Registers
    vmwrite(HOST_CR0, config->cr0);
    vmwrite(HOST_CR3, config->cr3);
    vmwrite(HOST_CR4, config->cr4);

    // RIP and RSP (The VMM entry point after a VM exit)
    vmwrite(HOST_RIP, config->rip);
    vmwrite(HOST_RSP, config->rsp);

    // Segment Selectors
    vmwrite(HOST_CS_SELECTOR, config->cs);
    vmwrite(HOST_SS_SELECTOR, config->ss);
    vmwrite(HOST_DS_SELECTOR, config->ds);
    vmwrite(HOST_ES_SELECTOR, config->es);
    vmwrite(HOST_FS_SELECTOR, config->fs);
    vmwrite(HOST_GS_SELECTOR, config->gs);
    vmwrite(HOST_TR_SELECTOR, config->tr);

    // Descriptor Table Bases
    vmwrite(HOST_GDTR_BASE, config->gdtr_base);
    vmwrite(HOST_IDTR_BASE, config->idtr_base);

    // Segment Bases (derived from the current host state)
    vmwrite(HOST_FS_BASE, read_msr(MSR_FS_BASE));
    vmwrite(HOST_GS_BASE, read_msr(MSR_GS_BASE));
    vmwrite(HOST_TR_BASE, get_desc64_base((struct desc64 *)(get_gdt_base1() + get_tr1())));

    // SYSENTER MSRs (also derived from the current host state)
    vmwrite(HOST_IA32_SYSENTER_CS, read_msr(MSR_IA32_SYSENTER_CS));
    vmwrite(HOST_IA32_SYSENTER_ESP, read_msr(MSR_IA32_SYSENTER_ESP));
    vmwrite(HOST_IA32_SYSENTER_EIP, read_msr(MSR_IA32_SYSENTER_EIP));
}

static const vmcs_field_t guest_state_fields[] = {
    // Control Registers
    VMCS_FIELD(GUEST_CR0, VMCS_FIELD_WIDTH_NATURAL, cr0),
    VMCS_FIELD(GUEST_CR3, VMCS_FIELD_WIDTH_NATURAL, cr3),
    VMCS_FIELD(GUEST_CR4, VMCS_FIELD_WIDTH_NATURAL, cr4),
    VMCS_FIELD(GUEST_DR7, VMCS_FIELD_WIDTH_NATURAL, dr7),

    // RIP, RSP, RFLAGS
    VMCS_FIELD(GUEST_RIP, VMCS_FIELD_WIDTH_NATURAL, mstate.rip),
    VMCS_FIELD(GUEST_RSP, VMCS_FIELD_WIDTH_NATURAL, mstate.rsp),
    VMCS_FIELD(GUEST_RFLAGS, VMCS_FIELD_WIDTH_NATURAL, mstate.rflags),

    // Segment Registers (Selector, Base, Limit, Access Rights)
    #define VMCS_SEGMENT_FIELDS(SEG_UPPER, seg_lower) \
    VMCS_FIELD(GUEST_##SEG_UPPER##_SELECTOR, VMCS_FIELD_WIDTH_16, seg_lower.selector), \
    VMCS_FIELD(GUEST_##SEG_UPPER##_BASE, VMCS_FIELD_WIDTH_NATURAL, seg_lower.base), \
    VMCS_FIELD(GUEST_##SEG_UPPER##_LIMIT, VMCS_FIELD_WIDTH_32, seg_lower.limit), \
    VMCS_FIELD(GUEST_##SEG_UPPER##_AR_BYTES, VMCS_FIELD_WIDTH_32, seg_lower.access_rights)

    VMCS_SEGMENT_FIELDS(CS, cs),
    VMCS_SEGMENT_FIELDS(SS, ss),
    VMCS_SEGMENT_FIELDS(DS, ds),
    VMCS_SEGMENT_FIELDS(ES, es),
    VMCS_SEGMENT_FIELDS(FS, fs),
    VMCS_SEGMENT_FIELDS(GS, gs),
    VMCS_SEGMENT_FIELDS(LDTR, ldtr),
    VMCS_SEGMENT_FIELDS(TR, tr),
    #undef VMCS_SEGMENT_FIELDS

    // Descriptor Tables
    #define VMCS_DTR_FIELDS(DTR_UPPER, dtr_lower) \
    VMCS_FIELD(GUEST_##DTR_UPPER##_BASE, VMCS_FIELD_WIDTH_NATURAL, dtr_lower.base), \
    VMCS_FIELD(GUEST_##DTR_UPPER##_LIMIT, VMCS_FIELD_WIDTH_16, dtr_lower.limit)
    VMCS_DTR_FIELDS(GDTR, gdtr),
    VMCS_DTR_FIELDS(IDTR, idtr),
    #undef VMCS_DTR_FIELDS

    // MSRs
    VMCS_FIELD(GUEST_IA32_DEBUGCTL, VMCS_FIELD_WIDTH_64, ia32_debugctl),
    VMCS_FIELD(GUEST_IA32_EFER, VMCS_FIELD_WIDTH_64, ia32_efer),
    VMCS_FIELD(GUEST_IA32_PAT, VMCS_FIELD_WIDTH_64, ia32_pat),
    VMCS_FIELD(GUEST_SYSENTER_CS, VMCS_FIELD_WIDTH_32, ia32_sysenter_cs),
    VMCS_FIELD(GUEST_SYSENTER_ESP, VMCS_FIELD_WIDTH_NATURAL, ia32_sysenter_esp),
    VMCS_FIELD(GUEST_SYSENTER_EIP, VMCS_FIELD_WIDTH_NATURAL, ia32_sysenter_eip),
};

static u64 read_field_from_snapshot(const vcpu_snapshot_t *snapshot, const vmcs_field_t *field) {
    void *ptr = (void*)((u8*)snapshot + field->snapshot_offset);
    switch (field->width) {
        case VMCS_FIELD_WIDTH_16: return *(u16*)ptr;
        case VMCS_FIELD_WIDTH_32: return *(u32*)ptr;
        case VMCS_FIELD_WIDTH_64: return *(u64*)ptr;
        case VMCS_FIELD_WIDTH_NATURAL: return *(size_t*)ptr;
    }
    return 0; // unreachable
}

static void write_field_to_snapshot(vcpu_snapshot_t *snapshot, const vmcs_field_t *field, u64 value) {
    void *ptr = (void*)((u8*)snapshot + field->snapshot_offset);
    switch (field->width) {
        case VMCS_FIELD_WIDTH_16: *(u16*)ptr = value; break;
        case VMCS_FIELD_WIDTH_32: *(u32*)ptr = value; break;
        case VMCS_FIELD_WIDTH_64: *(u64*)ptr = value; break;
        case VMCS_FIELD_WIDTH_NATURAL: *(size_t*)ptr = value; break;
    }
}

static void vmcs_apply_snapshot(vcpu_snapshot_t *snapshot) {
    for (size_t i = 0; i < sizeof(guest_state_fields) / sizeof(vmcs_field_t); i++) {
        const vmcs_field_t *field = &guest_state_fields[i];
        u64 value = read_field_from_snapshot(snapshot, field);

        // Special handling for unusable segments
        if (field->encoding == GUEST_CS_AR_BYTES || field->encoding == GUEST_SS_AR_BYTES ||
            field->encoding == GUEST_DS_AR_BYTES || field->encoding == GUEST_ES_AR_BYTES ||
            field->encoding == GUEST_FS_AR_BYTES || field->encoding == GUEST_GS_AR_BYTES ||
            field->encoding == GUEST_LDTR_AR_BYTES || field->encoding == GUEST_TR_AR_BYTES) {
            u16 selector = *(u16*)((u8*)snapshot + field->snapshot_offset - offsetof(struct segment_register_state, access_rights) + offsetof(struct segment_register_state, selector));
            if (selector == 0) {
                value = UNUSABLE_SEGMENT_AR;
            }
        }
        vmwrite(field->encoding, value);
    }
}

static void vmcs_capture_snapshot(vcpu_snapshot_t *snapshot) {
    for (size_t i = 0; i < sizeof(guest_state_fields) / sizeof(vmcs_field_t); i++) {
        const vmcs_field_t *field = &guest_state_fields[i];
        u64 value = vmread(field->encoding);
        write_field_to_snapshot(snapshot, field, value);
    }
}

void vm_layer_capture_snapshot(virtual_machine_t *vm, vcpu_snapshot_t *snapshot) {
    irq_status_t old_irq;
    store_irq_and_vmptrld(old_irq, VIRT_TO_PHYS(vm->vm_layer_private.vmcs_virt));

    memcpy(&snapshot->mstate, &vm->vcpu_state, 15 * sizeof(u64));
    memcpy(&snapshot->xsave_area, &vm->vcpu_state.xsave_area, sizeof(vm->vcpu_state.xsave_area));
    snapshot->mstate.ia32_xss = vm->vcpu_state.ia32_xss;
    snapshot->mstate.xcr0 = vm->vcpu_state.xcr0;

    vmcs_capture_snapshot(snapshot);

    irq_restore(old_irq);
}

void vm_layer_apply_snapshot(virtual_machine_t *vm, vcpu_snapshot_t *snapshot) {
    irq_status_t old_irq;
    store_irq_and_vmptrld(old_irq, VIRT_TO_PHYS(vm->vm_layer_private.vmcs_virt));

    vmcs_apply_snapshot(snapshot);

    u64 cr0_fixed0 = read_msr(MSR_IA32_VMX_CR0_FIXED0);
    u64 cr0_fixed1 = read_msr(MSR_IA32_VMX_CR0_FIXED1);
    vmwrite(GUEST_CR0, (snapshot->cr0 | cr0_fixed0) & cr0_fixed1);

    u64 cr4_fixed0 = read_msr(MSR_IA32_VMX_CR4_FIXED0);
    u64 cr4_fixed1 = read_msr(MSR_IA32_VMX_CR4_FIXED1);
    vmwrite(GUEST_CR4, ((snapshot->cr4 | cr4_fixed0) & cr4_fixed1) | CR4_VMXE);

    vmwrite(GUEST_IA32_PERF_GLOBAL_CTRL, 0);

    memcpy(&vm->vcpu_state, &snapshot->mstate, 15 * sizeof(u64));
    memcpy(&vm->vcpu_state.xsave_area, &snapshot->xsave_area, sizeof(vm->vcpu_state.xsave_area));
    // vm->vcpu_state.ia32_xss = snapshot->mstate.ia32_xss;
    vm->vcpu_state.ia32_xss = 0; // sorry dear :(
    vm->vcpu_state.xcr0 = snapshot->mstate.xcr0;

    irq_restore(old_irq);
}

void vm_layer_init_vm(virtual_machine_t *vm) {
    page_t* vmcs_page = alloc_pages(0);
    PANIC_IF(!vmcs_page, "Failed to allocate VMCS region");
    vm->vm_layer_private.vmcs_virt = PAGE_TO_VIRT(vmcs_page);
    memset(vm->vm_layer_private.vmcs_virt, 0, 0x1000);

    page_t* host_stack_pages = alloc_pages(0);
    PANIC_IF(!host_stack_pages, "Failed to allocate host stack");
    
    vm->vm_layer_private.host_stack = PAGE_TO_VIRT(host_stack_pages) + (PAGE_SIZE * HOST_STACK_PAGES);
    vm->vm_layer_private.host_stack -= 0x10;
    *(u64*) vm->vm_layer_private.host_stack = (u64) vm;

    vm->vmm_ctx.rip = (u64) vm_layer_run_vm;
    vm->vmm_ctx.rsp = (u64) vm->vm_layer_private.host_stack;

    u32 rev_id = REVISION_ID(read_msr(MSR_IA32_VMX_BASIC));
    *(u32*)vm->vm_layer_private.vmcs_virt = rev_id;

    int status = vmclear(VIRT_TO_PHYS(vm->vm_layer_private.vmcs_virt));
    PANIC_IF(status, "VMCLEAR failed");

    page_t* ept_base_page = alloc_pages(0);
    PANIC_IF(!ept_base_page, "Failed to allocate EPT base");
    vm->vm_layer_private.ept_base = PAGE_TO_VIRT(ept_base_page);
    memset(vm->vm_layer_private.ept_base, 0, PAGE_SIZE);

    gdt_ptr_t gdt;
    idt_ptr_t idt;
    asm volatile("sgdt %0" : "=m"(gdt));
    asm volatile("sidt %0" : "=m"(idt));

    load_with_default_exit_handlers(vm);

    vm->vm_layer_private.msr_map_page = PAGE_TO_VIRT(alloc_pages(0));
    memset(vm->vm_layer_private.msr_map_page, 0xFF, 0x1000);
    vm->vm_layer_private.io_map_pages = PAGE_TO_VIRT(alloc_pages(1));
    memset(vm->vm_layer_private.io_map_pages, 0xFF, 0x2000);
    allow_common_io_ports(vm->vm_layer_private.io_map_pages);

    irq_status_t old_irq;
    store_irq_and_vmptrld(old_irq, VIRT_TO_PHYS(vm->vm_layer_private.vmcs_virt));

    const vmcs_host_state_config_t host_config = {
        .cs = 0x08, .ss = 0x10, .ds = 0x10, .es = 0x10, .fs = 0x10, .gs = 0x10, .tr = 0x18,
        .cr0 = read_cr0(), .cr3 = read_cr3(), .cr4 = read_cr4(),
        .gdtr_base = gdt.base, .idtr_base = idt.base,
        .rip = (u64)vm_exit_handler_asm,
        .rsp = (u64)vm->vm_layer_private.host_stack
    };
    apply_host_state_config(&host_config);

    const vmcs_controls_config_t controls_config = {
        .pin_based_ctls = PIN_VMX_PREEMPTION_TIMER | PIN_EXT_INT_EXITING,
        .proc_based_ctls = PROC_ACTIVATE_SECONDARY_CONTROLS | PROC_ENABLE_MSR_BITMAPS | PROC_RDTSC_EXITING | PROC_USE_IO_BITMAPS,
        .secondary_proc_based_ctls = PROC2_ENABLE_RDTSCP | PROC2_ENABLE_EPT | PROC2_ENABLE_WAIT_PAUSE | (1 << 12) | (1 << 20),
        .exit_ctls = (1 << 9) | VM_EXIT_ACK_INT_ON_EXIT | (1 << 22),
        .entry_ctls = (1 << 9),
        .exception_bitmap = (1 << 6) // #UD
    };
    apply_controls_config(&controls_config);

    vmwrite(ADDR_OF_MSR_BITMAPS, VIRT_TO_PHYS((void*) vm->vm_layer_private.msr_map_page));
    
    vmwrite(VIRTUAL_PROCESSOR_ID, 0);

	vmwrite(VMCS_LINK_POINTER, -1ll);

    vmwrite(VMX_PREEMPTION_TIMER_VALUE, 0x10000000);

    vmwrite(CR0_GH_MASK, (1 << 31) | (1 << 0));
    vmwrite(CR0_READ_SHADOW, (1 << 31) | (1 << 0));

    vmwrite(ADDR_OF_IO_BITMAP_A, VIRT_TO_PHYS(vm->vm_layer_private.io_map_pages));
    vmwrite(ADDR_OF_IO_BITMAP_B, VIRT_TO_PHYS(vm->vm_layer_private.io_map_pages + 0x1000));
    vmwrite(EPT_POINTER, VIRT_TO_PHYS(vm->vm_layer_private.ept_base) | EPT_MEM_TYPE_WB | ((4 - 1) << 3));

	vmwrite(GUEST_INTERRUPTIBILITY_INFO, 0);
	vmwrite(GUEST_ACTIVITY_STATE, 0);

    irq_restore(old_irq);
}

void vm_layer_unload_vm(virtual_machine_t *vm) {
    free_pages(VIRT_TO_PAGE(vm->vm_layer_private.vmcs_virt), 0);
    free_pages(VIRT_TO_PAGE(vm->vm_layer_private.io_map_pages), 1);
    free_pages(VIRT_TO_PAGE(vm->vm_layer_private.msr_map_page), 0);

    // todo, memory leak
    free_pages(VIRT_TO_PAGE(vm->vm_layer_private.ept_base), 0);
}