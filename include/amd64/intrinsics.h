#ifndef __SVISOR_H_AMD64_INTRINSICS
#define __SVISOR_H_AMD64_INTRINSICS

#include "types.h"

#define MSR_IA32_SYSENTER_CS		    0x00000174
#define MSR_IA32_SYSENTER_ESP		    0x00000175
#define MSR_IA32_SYSENTER_EIP		    0x00000176

#define MSR_IA32_XSS			0x00000da0

#define MSR_TSC_DEADLINE 0x6E0
#define MSR_IA32_TSC_ADJUST             0x0000003b
#define MSR_IA32_MCG_CAP		0x00000179
#define MSR_IA32_MCG_STATUS		0x0000017a
#define MSR_IA32_MC0_STATUS		0x00000401
#define MSR_IA32_MC1_STATUS		0x00000405
#define MSR_IA32_MC2_STATUS		0x00000409
#define MSR_IA32_MC3_STATUS		0x00000411
#define MSR_IA32_MC4_STATUS		0x0000040D
#define MSR_IA32_MC5_STATUS     0x00000415
#define MSR_IA32_MC28_STATUS    0x00000471

#define MSR_IA32_APIC_BASE 0x1B
#define MSR_X2APIC_EOI 0x80B
#define MSR_X2APIC_SPURIOUS 0x80F
#define MSR_X2APIC_LVT_TIMER 0x832
#define MSR_X2APIC_TIMER_INIT_COUNT 0x838
#define MSR_X2APIC_TIMER_DIVIDE 0x83E

#define PAGE_FAULT_VECTOR 14
#define APIC_TIMER_VECTOR 0xE0
#define APIC_TIMER_PERIODIC (1 << 17)
#define APIC_TIMER_DIVIDE_BY_16 0x3

static inline unsigned long read_cr0(void) {
    unsigned long cr0_val;
    asm volatile (
        "mov %%cr0, %0"
        : "=r" (cr0_val)
    );
    return cr0_val;
}

static inline unsigned long read_cr3(void) {
    unsigned long cr3_val;
    asm volatile (
        "mov %%cr3, %0"
        : "=r" (cr3_val)
    );
    return cr3_val;
}

static inline unsigned long read_cr4(void) {
    unsigned long cr4_val;
    asm volatile (
        "mov %%cr4, %0"
        : "=r" (cr4_val)
    );
    return cr4_val;
}

static inline void write_cr0(unsigned long cr0_val) {
    asm volatile (
        "mov %0, %%cr0"
        :
        : "r" (cr0_val)
        : "memory"
    );
}

static inline void write_cr4(unsigned long cr4_val) {
    asm volatile (
        "mov %0, %%cr4"
        :
        : "r" (cr4_val)
        : "memory"
    );
}

static inline u64 read_msr(u32 msr) {
    u32 low, high;
    asm volatile (
        "rdmsr"
        : "=a" (low), "=d" (high)
        : "c" (msr)
    );
    return ((u64)high << 32) | low;
}

static inline void write_msr(u32 msr, u64 value) {
    asm volatile (
        "wrmsr"
        :
        : "c" (msr), "a" ((u32)value), "d" ((u32)(value >> 32))
    );
}

static inline u64 rdtsc(void) {
    u32 low, high;
    asm volatile("rdtsc" : "=a"(low), "=d"(high));
    return ((u64)high << 32) | low;
}

static inline int vmxon(u64 vmxon_region_phys)
{
    u8 cf, zf;

    asm volatile (
        "vmxon %[vmxon_region];"
        "setc %[cf];"          // Set cf byte to 1 if CF=1, else 0
        "setz %[zf];"          // Set zf byte to 1 if ZF=1, else 0
        : [cf] "=q"(cf), [zf] "=q"(zf)
        : [vmxon_region] "m"(vmxon_region_phys)
        : "memory", "cc"
    );

    if (cf) return 1;
    if (zf) return 2; // Should not happen for vmxon
    return 0;
}

static inline void lgdt(void* gdt_ptr) {
    asm volatile("lgdt (%0)" : : "r"(gdt_ptr));
}

static inline void lidt(void* idt_ptr) {
    asm volatile("lidt (%0)" : : "r"(idt_ptr));
}

static inline void ltr(u16 selector) {
    asm volatile("ltr %0" : : "r"(selector));
}

static inline int vmclear(u64 vmcs_region_phys) {
    u8 cf, zf;
    asm volatile (
        "vmclear %[vmcs_region];"
        "setc %[cf];"
        "setz %[zf];"
        : [cf] "=q"(cf), [zf] "=q"(zf)
        : [vmcs_region] "m"(vmcs_region_phys)
        : "memory", "cc"
    );
    if (cf) return 1; // VMCLEAR failed, CF=1
    if (zf) return 2; // VMCLEAR failed, ZF=1
    return 0;
}

static inline int vmptrld(u64 vmcs_region_phys) {
    u8 cf, zf;
    asm volatile (
        "vmptrld %[vmcs_region];"
        "setc %[cf];"
        "setz %[zf];"
        : [cf] "=q"(cf), [zf] "=q"(zf)
        : [vmcs_region] "m"(vmcs_region_phys)
        : "memory", "cc"
    );
    if (cf) return 1;
    if (zf) return 2;
    return 0;
}

#define store_irq_and_vmptrld(irq, vmcs_region_phys) { irq = irq_store_and_disable(); int ret = vmptrld(vmcs_region_phys); PANIC_IF(ret, "meow"); }

static inline u64 vmread(u64 field) {
    u64 value;
    asm volatile ("vmread %%rax, %%rdx" : "=d"(value) : "a"(field) : "cc");
    return value;
}

static inline void vmwrite(u64 field, u64 value) {
    asm volatile ("vmwrite %%rax, %%rdx" : : "a"(value), "d"(field) : "cc");
}

static inline void cpuid(unsigned int *eax, unsigned int *ebx,
                                unsigned int *ecx, unsigned int *edx) {
    asm volatile("cpuid"
                 : "=a"(*eax), "=b"(*ebx), "=c"(*ecx), "=d"(*edx)
                 : "0"(*eax), "2"(*ecx));
}

#endif