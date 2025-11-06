// TO BE DIRECTLY INCLUDED IN include/handover.h

struct segment_register_state {
    u16 selector;
    u64 base;
    u32 limit;
    u32 access_rights;
} __attribute__((packed));

struct descriptor_table_state {
    u16 limit;
    u64 base;
} __attribute__((packed));

struct momentary_state {
    u64 rax;
    u64 rbx;
    u64 rcx;
    u64 rdx;
    u64 rsi;
    u64 rdi;
    u64 rbp;
    u64 r8;
    u64 r9;
    u64 r10;
    u64 r11;
    u64 r12;
    u64 r13;
    u64 r14;
    u64 r15;

    /* Core Execution State */
    u64 rip;
    u64 rsp;
    u64 rflags;

    u64 xcr0;
    u64 ia32_xss;
};


typedef struct {
    struct momentary_state mstate;

    /* Control Registers */
    u64 cr0;
    u64 cr3;
    u64 cr4;
    u64 dr7;

    /* Segment Registers */
    struct segment_register_state cs;
    struct segment_register_state ss;
    struct segment_register_state ds;
    struct segment_register_state es;
    struct segment_register_state fs;
    struct segment_register_state gs;
    struct segment_register_state ldtr; // LDT Register
    struct segment_register_state tr;   // Task Register

    /* Descriptor Table Registers */
    struct descriptor_table_state gdtr;
    struct descriptor_table_state idtr;

    /* Key Model-Specific Registers (MSRs) */
    u64 ia32_debugctl;
    u64 ia32_efer;
    u64 ia32_pat;
    u32 ia32_sysenter_cs;
    u64 ia32_sysenter_esp;
    u64 ia32_sysenter_eip;

    __attribute__((aligned(64))) u8 xsave_area[1024];

    u64 apic_lvt_timer;
    u64 apic_initial_count;
    u64 apic_current_count;
    u64 apic_divide_config;
} vcpu_snapshot_t;