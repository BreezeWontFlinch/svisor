#ifndef __SVISOR_H_SVISOR
#define __SVISOR_H_SVISOR

#include "container.h"
#include "heap.h"
#include <cpu.h>

#ifdef __x86_64
#include <amd64/vtx.h>
#endif

typedef struct {
    vcpu_state_t vcpu_state;

    cpu_context_t vmm_ctx;

    vm_layer_private_t vm_layer_private;

    struct list_elem global_list_elem;

    int id;
} virtual_machine_t;

void svisor_init();

virtual_machine_t *svisor_new_vm();

void svisor_remove_vm(virtual_machine_t *vm);

virtual_machine_t *svisor_get_vm_by_id(int id);

void svisor_activate_vm(virtual_machine_t *vm);

void svisor_deactivate_vm(virtual_machine_t *vm);

void arch_init_sched(virtual_machine_t *vm);

virtual_machine_t *svisor_sched();

void vm_layer_init_vm(virtual_machine_t *vm);

void vm_layer_unload_vm(virtual_machine_t *vm);

void vm_layer_run_vm();

void vm_layer_map(virtual_machine_t *vm, size_t gpa, size_t hpa, size_t size, u32 flags);

bool vm_layer_get_hpa(virtual_machine_t *vm, size_t gpa, size_t *out_hpa);

void vm_layer_apply_snapshot(virtual_machine_t *vm, vcpu_snapshot_t *snapshot);

void vm_layer_capture_snapshot(virtual_machine_t *vm, vcpu_snapshot_t *snapshot);

typedef struct {
    enum {
        VM_ADDR_PHYS, VM_ADDR_VIRT
    } type;

    size_t val;
} vm_addr_t;

bool vm_layer_copy_from_vm(virtual_machine_t *vm, void *dst, vm_addr_t src, size_t sz);

bool vm_layer_copy_to_vm(virtual_machine_t *vm, vm_addr_t dst, void* src, size_t sz);

#endif
