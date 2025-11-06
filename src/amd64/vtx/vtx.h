#include "svisor.h"
#include "types.h"

#define HOST_STACK_PAGES 1

extern void vm_exit_handlers_init();

extern void vm_exit_handler_asm();

void ept_init();

void apic_timer_init();

virtual_machine_t *context_switch_to(virtual_machine_t *vm);

typedef struct {
    u32 pin_based_ctls;
    u32 proc_based_ctls;
    u32 secondary_proc_based_ctls;
    u32 exit_ctls;
    u32 entry_ctls;
    u32 exception_bitmap;
} vmcs_controls_config_t;

typedef struct {
    u16 cs, ss, ds, es, fs, gs, tr;
    u64 cr0, cr3, cr4;
    u64 gdtr_base, idtr_base;
    u64 rip, rsp;
} vmcs_host_state_config_t;

void apply_controls_config(const vmcs_controls_config_t* config);

void apply_host_state_config(const vmcs_host_state_config_t *config);

typedef void (*vm_exit_handler_fn)(virtual_machine_t *vm);

struct exit_handler_table {
    vm_exit_handler_fn handlers[256];
};

void load_with_default_exit_handlers(virtual_machine_t *vm);

void load_with_victim_exit_handlers(virtual_machine_t *vm);