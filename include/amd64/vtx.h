#ifndef __SVISOR_H_AMD64_VTX
#define __SVISOR_H_AMD64_VTX

#define CR4_VMXE (1 << 13)
#define CR4_OSXSAVE (1 << 18)

#define MSR_IA32_FEATURE_CONTROL 0x3a
#define MSR_IA32_VMX_BASIC 0x480
#define FEATURE_CONTROL_VMXON_ENABLED_OUTSIDE_SMX (1 << 2)
#define REVISION_ID(vmx_basic) (vmx_basic & ((1UL << 32) - 1))

#define MSR_IA32_VMX_PINBASED_CTLS      0x481
#define MSR_IA32_VMX_PROCBASED_CTLS     0x482
#define MSR_IA32_VMX_EXIT_CTLS          0x483
#define MSR_IA32_VMX_ENTRY_CTLS         0x484
#define MSR_IA32_VMX_PROCBASED_CTLS2    0x48B

#define MSR_IA32_VMX_TRUE_PINBASED_CTLS  0x0000048d
#define MSR_IA32_VMX_TRUE_PROCBASED_CTLS 0x0000048e
#define MSR_IA32_VMX_TRUE_EXIT_CTLS      0x0000048f
#define MSR_IA32_VMX_TRUE_ENTRY_CTLS     0x00000490

#define MSR_FS_BASE		0xc0000100 /* 64bit FS base */
#define MSR_GS_BASE		0xc0000101 /* 64bit GS base */

/* credits: https://github.com/shubham0d/ProtoVirt/blob/master/macro.h */
// CH B.3.1
// Table B-8. Encodings for 32-Bit Control Fields
#define PIN_BASED_VM_EXEC_CONTROLS		0x00004000
#define PROC_BASED_VM_EXEC_CONTROLS		0x00004002
#define PROC2_BASED_VM_EXEC_CONTROLS	0x0000401e
#define VM_EXIT_CONTROLS				0x0000400c
#define VM_ENTRY_CONTROLS				0x00004012
#define CPU_BASED_ACTIVATE_SECONDARY_CONTROLS	0x80000000
#define VIRTUAL_PROCESSOR_ID			0x00000000
#define POSTED_INTR_NV					0x00000002
#define PAGE_FAULT_ERROR_CODE_MASK		0x00004006
#define PAGE_FAULT_ERROR_CODE_MATCH		0x00004008
#define CR3_TARGET_COUNT				0x0000400a
#define VM_EXIT_HOST_ADDR_SPACE_SIZE	0x00000200
#define VM_EXIT_MSR_STORE_COUNT			0x0000400e
#define VM_EXIT_MSR_LOAD_COUNT			0x00004010
#define TPR_THRESHOLD					0x0000401c
#define VM_ENTRY_MSR_LOAD_COUNT			0x00004014
#define VM_ENTRY_INTR_INFO_FIELD		0x00004016
#define VM_ENTRY_EXCEPTION_ERR_CODE_FIELD		0x00004018
#define CR0_GUEST_HOST_MASK				0x00006000
#define CR4_GUEST_HOST_MASK				0x00006002
#define CR0_READ_SHADOW					0x00006004
#define CR4_READ_SHADOW					0x00006006
#define VM_ENTRY_IA32E_MODE				0x00000200

#define EXCEPTION_BITMAP				0x00004004
// CH B.2.1
// Table B-4. Encodings for 64-Bit Control Fields
#define ADDR_OF_MSR_BITMAPS						0x00002004
#define ADDR_OF_IO_BITMAP_A						0x00002000
#define ADDR_OF_IO_BITMAP_B						0x00002002
#define EPT_POINTER						0x0000201a

#define CR0_GH_MASK						0x00006000
#define CR4_GH_MASK						0x00006002



// for checks on host control registers
#define HOST_CR0						0x00006c00
#define	HOST_CR3						0x00006c02
#define	HOST_CR4						0x00006c04
// CH B.1.3, Vol 3
#define HOST_ES_SELECTOR				0x00000c00
#define HOST_CS_SELECTOR				0x00000c02
#define HOST_SS_SELECTOR				0x00000c04
#define HOST_DS_SELECTOR				0x00000c06
#define HOST_FS_SELECTOR				0x00000c08
#define HOST_GS_SELECTOR				0x00000c0a
#define HOST_TR_SELECTOR				0x00000c0c
#define HOST_FS_BASE					0x00006c06
#define HOST_GS_BASE					0x00006c08
#define HOST_TR_BASE					0x00006c0a
#define HOST_GDTR_BASE					0x00006c0c
#define HOST_IDTR_BASE					0x00006c0e
#define HOST_IA32_SYSENTER_ESP			0x00006c10
#define HOST_IA32_SYSENTER_EIP			0x00006c12
#define HOST_IA32_SYSENTER_CS			0x00004c00
#define HOST_RSP						0x00006c14
#define	HOST_RIP						0x00006c16
#define VM_EXIT_LOAD_IA32_PAT			0x00080000
#define VM_EXIT_LOAD_IA32_EFER			0x00200000
#define VM_EXIT_LOAD_IA32_PERF_GLOBAL_CTRL	0x00001000
#define MSR_IA32_CR_PAT					0x00000277
#define MSR_EFER						0xc0000080
#define MSR_CORE_PERF_GLOBAL_CTRL		0x0000038f
#define HOST_IA32_PAT					0x00002c00
#define HOST_IA32_EFER					0x00002c02
#define HOST_IA32_PERF_GLOBAL_CTRL		0x00002c04

// for Initializing guest control area
#define UNUSABLE_SEGMENT_AR 0x10000
// CH B.1.2, Vol 3
#define GUEST_ES_SELECTOR				0x00000800
#define GUEST_CS_SELECTOR				0x00000802
#define GUEST_SS_SELECTOR				0x00000804
#define GUEST_DS_SELECTOR				0x00000806
#define GUEST_FS_SELECTOR				0x00000808
#define GUEST_GS_SELECTOR				0x0000080a
#define GUEST_LDTR_SELECTOR				0x0000080c
#define GUEST_TR_SELECTOR				0x0000080e
// CH B.1.3, Vol 3
#define GUEST_IA32_DEBUGCTL				0x00002802
#define GUEST_IA32_PAT					0x00002804
#define GUEST_IA32_EFER					0x00002806
#define GUEST_IA32_PERF_GLOBAL_CTRL		0x00002808
// CH B.3.3, Vol 3
#define GUEST_ES_LIMIT					0x00004800
#define GUEST_CS_LIMIT					0x00004802
#define GUEST_SS_LIMIT					0x00004804
#define GUEST_DS_LIMIT					0x00004806
#define GUEST_FS_LIMIT					0x00004808
#define GUEST_GS_LIMIT					0x0000480a
#define GUEST_LDTR_LIMIT				0x0000480c
#define GUEST_TR_LIMIT					0x0000480e
#define GUEST_GDTR_LIMIT				0x00004810
#define GUEST_IDTR_LIMIT				0x00004812
#define GUEST_ES_AR_BYTES				0x00004814
#define GUEST_CS_AR_BYTES				0x00004816
#define GUEST_SS_AR_BYTES				0x00004818
#define GUEST_DS_AR_BYTES				0x0000481a
#define GUEST_FS_AR_BYTES				0x0000481c
#define GUEST_GS_AR_BYTES				0x0000481e
#define GUEST_LDTR_AR_BYTES				0x00004820
#define GUEST_TR_AR_BYTES				0x00004822
// CH B.4.3, Vol 3
#define GUEST_CR0						0x00006800
#define GUEST_CR3						0x00006802
#define GUEST_CR4						0x00006804
#define GUEST_ES_BASE					0x00006806
#define GUEST_CS_BASE					0x00006808
#define GUEST_SS_BASE					0x0000680a
#define GUEST_DS_BASE					0x0000680c
#define GUEST_FS_BASE					0x0000680e
#define GUEST_GS_BASE					0x00006810
#define GUEST_LDTR_BASE					0x00006812
#define GUEST_TR_BASE					0x00006814
#define GUEST_GDTR_BASE					0x00006816
#define GUEST_IDTR_BASE					0x00006818
#define GUEST_DR7						0x0000681a
#define	GUEST_RSP						0x0000681c
#define	GUEST_RIP						0x0000681e
#define	GUEST_RFLAGS					0x00006820
#define VMCS_LINK_POINTER				0x00002800
#define GUEST_INTR_STATUS				0x00000810
#define GUEST_PML_INDEX					0x00000812
#define GUEST_INTERRUPTIBILITY_INFO		0x00004824
#define GUEST_ACTIVITY_STATE			0X00004826
#define GUEST_SYSENTER_CS				0x0000482A
#define VMX_PREEMPTION_TIMER_VALUE		0x0000482E
#define GUEST_PENDING_DBG_EXCEPTIONS	0x00006822
#define GUEST_SYSENTER_ESP				0x00006824
#define GUEST_SYSENTER_EIP				0x00006826

#define PROC_ACTIVATE_SECONDARY_CONTROLS		(1 << 31)
#define PROC_RDTSC_EXITING                      (1 << 12)
#define PROC_UNCOND_IO_EXITING                 (1 << 24)
#define PROC_ENABLE_MSR_BITMAPS                 (1 << 28)
#define PROC_USE_IO_BITMAPS                  (1 << 25)
#define PIN_VMX_PREEMPTION_TIMER                (1 << 6)
#define PIN_TSC_OFFSETTING                      (1 << 3)
#define PIN_EXT_INT_EXITING                     (1 << 0)
#define PROC2_ENABLE_EPT                        (1 << 1)
#define PROC2_ENABLE_RDTSCP                     (1 << 3)
#define PROC2_ENABLE_WAIT_PAUSE                 (1 << 26)
#define PROC2_VIRTUALISE_APIC_ACCESS                 (1 << 0)
#define VM_EXIT_ACK_INT_ON_EXIT                 (1 << 15)
#define PROC_INTERRUPT_WINDOW_EXITING           (1 << 2)
#define VM_EXIT_INT_INFO    0x00004404
#define VM_EXIT_INT_ERR_CODE    0x00004406
#define APIC_ACCESS_ADDR                0x00002014
#define VIRTUAL_APIC_PAGE_ADDR          0x00002012
#define PROC2_VIRTUAL_INTR_DELIVERY     (1 << 9)

#define MSR_IA32_VMX_CR0_FIXED0         0x00000486
#define MSR_IA32_VMX_CR0_FIXED1         0x00000487
#define MSR_IA32_VMX_CR4_FIXED0         0x00000488
#define MSR_IA32_VMX_CR4_FIXED1         0x00000489

#define VM_EXIT_REASON			 		0x00004402
#define VM_INSTRUCTION_ERROR			0x00004000  // CH 26.1, Vol 3
#define VM_EXIT_QUALIFICATION           0x00006400
#define VM_EXIT_INST_LEN           0x0000440c
#define GUEST_PHYSICAL_ADDRESS          0x2400

#define EXIT_REASON_EXCEPTION_NMI       0
#define EXIT_REASON_EXTERNAL_INTERRUPT  1
#define EXIT_REASON_TRIPLE_FAULT        2
#define EXIT_REASON_INIT                3
#define EXIT_REASON_SIPI                4
#define EXIT_REASON_IO_SMI              5
#define EXIT_REASON_OTHER_SMI           6
#define EXIT_REASON_INTR_WINDOW   7
#define EXIT_REASON_PENDING_VIRT_NMI    8
#define EXIT_REASON_TASK_SWITCH         9
#define EXIT_REASON_CPUID               10
#define EXIT_REASON_GETSEC              11
#define EXIT_REASON_HLT                 12
#define EXIT_REASON_INVD                13
#define EXIT_REASON_INVLPG              14
#define EXIT_REASON_RDPMC               15
#define EXIT_REASON_RDTSC               16
#define EXIT_REASON_RSM                 17
#define EXIT_REASON_VMCALL              18
#define EXIT_REASON_VMCLEAR             19
#define EXIT_REASON_VMLAUNCH            20
#define EXIT_REASON_VMPTRLD             21
#define EXIT_REASON_VMPTRST             22
#define EXIT_REASON_VMREAD              23
#define EXIT_REASON_VMRESUME            24
#define EXIT_REASON_VMWRITE             25
#define EXIT_REASON_VMXOFF              26
#define EXIT_REASON_VMXON               27
#define EXIT_REASON_CR_ACCESS           28
#define EXIT_REASON_DR_ACCESS           29
#define EXIT_REASON_IO_INSTRUCTION      30
#define EXIT_REASON_MSR_READ            31
#define EXIT_REASON_MSR_WRITE           32
#define EXIT_REASON_INVALID_GUEST_STATE 33
#define EXIT_REASON_MSR_LOADING         34
#define EXIT_REASON_MWAIT_INSTRUCTION   36
#define EXIT_REASON_MONITOR_TRAP_FLAG   37
#define EXIT_REASON_MONITOR_INSTRUCTION 39
#define EXIT_REASON_PAUSE_INSTRUCTION   40
#define EXIT_REASON_MCE_DURING_VMENTRY  41
#define EXIT_REASON_TPR_BELOW_THRESHOLD 43
#define EXIT_REASON_APIC_ACCESS         44
#define EXIT_REASON_ACCESS_GDTR_OR_IDTR 46
#define EXIT_REASON_ACCESS_LDTR_OR_TR   47
#define EXIT_REASON_EPT_VIOLATION       48
#define EXIT_REASON_EPT_MISCONFIG       49
#define EXIT_REASON_INVEPT              50
#define EXIT_REASON_RDTSCP              51
#define EXIT_REASON_VMX_PREEMPTION_TIMER_EXPIRED     52
#define EXIT_REASON_INVVPID             53
#define EXIT_REASON_WBINVD              54
#define EXIT_REASON_XSETBV              55
#define EXIT_REASON_APIC_WRITE          56
#define EXIT_REASON_RDRAND              57
#define EXIT_REASON_INVPCID             58
#define EXIT_REASON_RDSEED              61
#define EXIT_REASON_PML_FULL            62
#define EXIT_REASON_XSAVES              63
#define EXIT_REASON_XRSTORS             64
#define EXIT_REASON_PCOMMIT             65
#define EXIT_REASON_TPAUSE              68

#include <types.h>

struct exit_handler_table;

typedef struct exit_handler_table exit_handler_table_t;

typedef struct {
    void *vmcs_virt;

    void *host_stack;

    void *ept_base;

    u64 pending_interrupts[4];

    const exit_handler_table_t *eh_tbl;

    bool to_be_resumed;

    u8  virtual_apic_timer_vector;
    bool virtual_apic_timer_is_periodic;
    u32 virtual_apic_timer_initial_count;
    bool virtual_apic_timer_is_tsc_deadline;
    bool virtual_apic_timer_to_be_injected;

    u8 eoi_to_be_blocked;

    void *msr_map_page;
    void *io_map_pages;
} vm_layer_private_t;

typedef struct {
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

    __attribute__((aligned(64))) u8 xsave_area[1024];

    u64 xcr0;
    u64 ia32_xss;
} vcpu_state_t;

#include <handover.h>

typedef enum {
    VMCS_FIELD_WIDTH_16,
    VMCS_FIELD_WIDTH_32,
    VMCS_FIELD_WIDTH_64,
    VMCS_FIELD_WIDTH_NATURAL, // size_t
} vmcs_field_width_t;

typedef struct {
    u32 encoding;
    vmcs_field_width_t width;
    const char* name;
    size_t snapshot_offset;
} vmcs_field_t;

#define VMCS_FIELD(_encoding, _width, snapshot_member) { \
    .encoding = (_encoding), \
    .width = (_width), \
    .name = #snapshot_member, \
    .snapshot_offset = offsetof(vcpu_snapshot_t, snapshot_member) \
}

#define TIMER_INTERVAL 12000000

#endif
