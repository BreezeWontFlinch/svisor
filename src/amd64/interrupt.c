#include "amd64/cpu.h"
#include "amd64/dts.h"
#include "amd64/intrinsics.h"
#include "amd64/mem.h"
#include "heap.h"
#include "mem.h"
#include "panic.h"
#include "svisor.h"
#include <string.h>
#include <amd64/hardcoded.h>

extern virtual_machine_t *switch_to_asm(cpu_context_t *curr_ctx, cpu_context_t *to_ctx);
virtual_machine_t *context_switch_to(virtual_machine_t *vm) {
    return (virtual_machine_t*)(((u64) switch_to_asm(&curr_vm()->vmm_ctx, &vm->vmm_ctx)) - offsetof(virtual_machine_t, vmm_ctx));
}

void apic_timer_init() {
    u64 apic_base_msr = read_msr(MSR_IA32_APIC_BASE);
    apic_base_msr |= (1 << 10);
    apic_base_msr |= (1 << 11);
     write_msr(MSR_IA32_APIC_BASE, apic_base_msr);
 
    u64 spurious_reg = read_msr(MSR_X2APIC_SPURIOUS);
    write_msr(MSR_X2APIC_SPURIOUS, spurious_reg | (1 << 8));
 
    write_msr(MSR_X2APIC_TIMER_DIVIDE, APIC_TIMER_DIVIDE_BY_16);
    write_msr(MSR_X2APIC_LVT_TIMER, APIC_TIMER_VECTOR | APIC_TIMER_PERIODIC);
    write_msr(MSR_X2APIC_TIMER_INIT_COUNT, APIC_TIMER_INIT_COUNT);
}

void apic_eoi() {
    write_msr(MSR_X2APIC_EOI, 0);
}

typedef struct {
    u64 r15, r14, r13, r12, r11, r10, r9, r8;
    u64 rbp, rdi, rsi, rdx, rcx, rbx, rax;
    
    u64 vector;
    u64 error_code;
    
    u64 rip, cs, rflags, rsp, ss;
} __attribute__((packed)) interrupt_frame_t;

static void swap_isr_context(interrupt_frame_t *int_frame, virtual_machine_t *next_vm) {
    virtual_machine_t *curr_vm = *(virtual_machine_t**) ((int_frame->rsp & ~0xfff) + 0xff0);

    cpu_context_t *save_ctx = &curr_vm->vmm_ctx;
    save_ctx->r15 = int_frame->r15;
    save_ctx->r14 = int_frame->r14;
    save_ctx->r13 = int_frame->r13;
    save_ctx->r12 = int_frame->r12;
    save_ctx->r11 = int_frame->r11;
    save_ctx->r10 = int_frame->r10;
    save_ctx->r9  = int_frame->r9;
    save_ctx->r8  = int_frame->r8;
    save_ctx->rbp = int_frame->rbp;
    save_ctx->rdi = int_frame->rdi;
    save_ctx->rsi = int_frame->rsi;
    save_ctx->rdx = int_frame->rdx;
    save_ctx->rcx = int_frame->rcx;
    save_ctx->rbx = int_frame->rbx;
    save_ctx->rax = int_frame->rax;
    save_ctx->rip = int_frame->rip;
    save_ctx->rsp = int_frame->rsp;
    save_ctx->rflags = int_frame->rflags;

    cpu_context_t *load_ctx = &next_vm->vmm_ctx;
    int_frame->r15 = load_ctx->r15;
    int_frame->r14 = load_ctx->r14;
    int_frame->r13 = load_ctx->r13;
    int_frame->r12 = load_ctx->r12;
    int_frame->r11 = load_ctx->r11;
    int_frame->r10 = load_ctx->r10;
    int_frame->r9  = load_ctx->r9;
    int_frame->r8  = load_ctx->r8;
    int_frame->rbp = load_ctx->rbp;
    int_frame->rdi = load_ctx->rdi;
    int_frame->rsi = load_ctx->rsi;
    int_frame->rdx = load_ctx->rdx;
    int_frame->rcx = load_ctx->rcx;
    int_frame->rbx = load_ctx->rbx;
    int_frame->rax = load_ctx->rax;
    int_frame->rip = load_ctx->rip;
    int_frame->rsp = load_ctx->rsp;
    int_frame->rflags = load_ctx->rflags;
}

void generic_isr_handler(interrupt_frame_t *int_frame) {
    int vector = int_frame->vector;
    if (int_frame->rsp < 0x1000) {
        panic("?");
    }
    virtual_machine_t *curr_vm = *(virtual_machine_t**) ((int_frame->rsp & ~0xfff) + 0xff0);

    switch (vector) {
        case APIC_TIMER_VECTOR:{
            virtual_machine_t *next_vm = svisor_sched();
            if (next_vm != curr_vm) {
                swap_isr_context(int_frame, next_vm);
            }
            apic_eoi();

            break;
        }

        case PAGE_FAULT_VECTOR:{
            panic("meow?");
            break;
        }

        default:{
            if (vector >= 32 && vector <= 47) {
                virtual_machine_t *victim = svisor_get_vm_by_id(0);

                int index = vector / 64;
                int bit = vector % 64;
                victim->vm_layer_private.pending_interrupts[index] |= (1ULL << bit);
                vmptrld(VIRT_TO_PHYS(victim->vm_layer_private.vmcs_virt));
                u32 proc_controls = vmread(PROC_BASED_VM_EXEC_CONTROLS);
                vmwrite(PROC_BASED_VM_EXEC_CONTROLS, proc_controls | PROC_INTERRUPT_WINDOW_EXITING);
                vmptrld(VIRT_TO_PHYS(curr_vm->vm_layer_private.vmcs_virt));
            
                break;
            }
            if (vector == 0xec) {
                apic_eoi();
                break;
            }

            panic("lol");
            break;
        }
    }
}

// GDT Selectors
#define GDT_NULL_SELECTOR           0x00
#define GDT_KERNEL_CODE_SELECTOR    0x08
#define GDT_KERNEL_DATA_SELECTOR    0x10
#define GDT_TSS_SELECTOR            0x18
#define GDT_ENTRIES                 5

// GDT, TSS, and IDT structures
static gdt_entry_t* g_gdt;
static tss_t* g_tss;
static idt_entry_t* g_idt;

static gdt_ptr_t g_gdt_ptr;
static idt_ptr_t g_idt_ptr;

// Set up a standard GDT entry for code or data.
static void gdt_set_entry(gdt_entry_t *g_gdt, int index, u32 base, u32 limit, u8 access, u8 granularity) {
    g_gdt[index].base_low    = (base & 0xFFFF);
    g_gdt[index].base_middle = (base >> 16) & 0xFF;
    g_gdt[index].base_high   = (base >> 24) & 0xFF;

    g_gdt[index].limit_low   = (limit & 0xFFFF);
    g_gdt[index].granularity = ((limit >> 16) & 0x0F) | (granularity & 0xF0);

    g_gdt[index].access      = access;
}

// Set up the 16-byte TSS entry.
static void gdt_set_tss_entry(gdt_entry_t *g_gdt, int index, u64 base, u32 limit, u8 access, u8 flags) {
    tss_entry_t* tss_entry = (tss_entry_t*)&g_gdt[index];

    tss_entry->base_low    = base & 0xFFFF;
    tss_entry->base_middle = (base >> 16) & 0xFF;
    tss_entry->base_high   = (base >> 24) & 0xFF;
    tss_entry->base_upper  = (base >> 32) & 0xFFFFFFFF;

    tss_entry->limit_low   = limit & 0xFFFF;
    tss_entry->limit_high_and_flags = ((limit >> 16) & 0x0F) | (flags & 0xF0);

    tss_entry->access      = access;
    tss_entry->reserved    = 0;
}

static void idt_set_gate(u8 num, u64 base, u16 sel, u8 flags) {
    g_idt[num].offset_low = (base & 0xFFFF);
    g_idt[num].offset_mid = (base >> 16) & 0xFFFF;
    g_idt[num].offset_high = (base >> 32) & 0xFFFFFFFF;
    g_idt[num].selector = sel;
    g_idt[num].ist = 0;
    g_idt[num].type_attr = flags;
    g_idt[num].reserved = 0;
}

void init_descriptor_tables() {
    // Allocate memory for GDT, TSS, and IDT
    g_gdt = kmalloc(sizeof(gdt_entry_t) * GDT_ENTRIES);
    g_tss = kmalloc(sizeof(tss_t));
    g_idt = kmalloc(sizeof(idt_entry_t) * 256);
    PANIC_IF(!g_gdt || !g_tss || !g_idt, "Failed to allocate descriptor tables");

    memset(g_gdt, 0, sizeof(gdt_entry_t) * GDT_ENTRIES);
    memset(g_tss, 0, sizeof(tss_t));
    memset(g_idt, 0, sizeof(idt_entry_t) * 256);

    // --- GDT Setup ---
    // 0x00: Null Descriptor
    gdt_set_entry(g_gdt, 0, 0, 0, 0, 0);
    // 0x08: Kernel Code Segment (64-bit)
    // Access: Present, DPL 0, Executable, Code
    // Granularity: 4K pages, Long Mode
    gdt_set_entry(g_gdt, 1, 0, 0xFFFFF, 0x9A, 0xAF);
    // 0x10: Kernel Data Segment (64-bit)
    // Access: Present, DPL 0, Writable, Data
    // Granularity: 4K pages
    gdt_set_entry(g_gdt, 2, 0, 0xFFFFF, 0x92, 0xCF);
    // 0x18: TSS
    gdt_set_tss_entry(g_gdt, 3, (u64)g_tss, sizeof(tss_t) - 1, 0x89, 0x00);

    // --- TSS Setup ---
    // Allocate a stack for Ring 0 exceptions/interrupts
    void* kernel_stack = kmalloc(PAGE_SIZE * 4);
    PANIC_IF(!kernel_stack, "Failed to allocate kernel stack");
    g_tss->rsp0 = (u64)kernel_stack + (PAGE_SIZE * 4);
    g_tss->iomap_base = sizeof(tss_t);

    // --- Load GDT and Segments ---
    g_gdt_ptr.limit = (sizeof(gdt_entry_t) * GDT_ENTRIES) - 1;
    g_gdt_ptr.base = (u64)g_gdt;
    lgdt(&g_gdt_ptr);

    // Reload segment registers to use the new GDT
    asm volatile(
        "push %0\n\t"
        "lea 1f(%%rip), %%rax\n\t"
        "push %%rax\n\t"
        "lretq\n\t"
        "1:\n\t"
        "mov %1, %%ds\n\t"
        "mov %1, %%es\n\t"
        "mov %1, %%fs\n\t"
        "mov %1, %%gs\n\t"
        "mov %1, %%ss\n\t"
        : : "i"(GDT_KERNEL_CODE_SELECTOR), "r"((u16)GDT_KERNEL_DATA_SELECTOR) : "rax", "memory"
    );

    // Load the Task Register
    ltr(GDT_TSS_SELECTOR);

    // --- IDT Setup ---
    // Create a table of ISR stubs in a new assembly file
    extern void* isr_stubs[256]; // This will be defined in interrupts.S
    for (int i = 0; i < 256; i++) {
        // 0x8E: Present, DPL 0, 64-bit Interrupt Gate
        idt_set_gate(i, (u64)isr_stubs[i], GDT_KERNEL_CODE_SELECTOR, 0x8E);
    }

    // --- Load IDT ---
    g_idt_ptr.limit = (sizeof(idt_entry_t) * 256) - 1;
    g_idt_ptr.base = (u64)g_idt;
    lidt(&g_idt_ptr);

    write_msr(MSR_IA32_SYSENTER_CS, 0x08);
    write_msr(MSR_IA32_SYSENTER_EIP, 0x0);
    write_msr(MSR_IA32_SYSENTER_ESP, 0x0);
}