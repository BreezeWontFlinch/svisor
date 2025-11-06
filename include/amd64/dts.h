#ifndef __SVISOR_H_AMD64_DESCRIPTOR_TABLES
#define __SVISOR_H_AMD64_DESCRIPTOR_TABLES

#include <types.h>

typedef struct {
    u16 limit_low;
    u16 base_low;
    u8  base_middle;
    u8  access;
    u8  granularity;
    u8  base_high;
} __attribute__((packed)) gdt_entry_t;

// GDT Pointer (GDTR)
typedef struct {
    u16 limit;
    u64 base;
} __attribute__((packed)) gdt_ptr_t;

typedef struct {
    u16 limit_low;
    u16 base_low;
    u8  base_middle;
    u8  access;
    u8  limit_high_and_flags;
    u8  base_high;
    u32 base_upper;
    u32 reserved;
} __attribute__((packed)) tss_entry_t;

typedef struct {
    u32 reserved0;
    u64 rsp0;       // Stack pointer for Ring 0
    u64 rsp1;       // Stack pointer for Ring 1
    u64 rsp2;       // Stack pointer for Ring 2
    u64 reserved1;
    u64 ist[7];     // Interrupt Stack Table
    u64 reserved2;
    u16 reserved3;
    u16 iomap_base; // I/O Map Base Address
} __attribute__((packed)) tss_t;

// IDT Gate Descriptor for 64-bit mode
typedef struct {
    u16 offset_low;
    u16 selector;
    u8  ist;
    u8  type_attr;
    u16 offset_mid;
    u32 offset_high;
    u32 reserved;
} __attribute__((packed)) idt_entry_t;

// IDT Pointer (IDTR)
typedef struct {
    u16 limit;
    u64 base;
} __attribute__((packed)) idt_ptr_t;

void init_descriptor_tables();

#endif