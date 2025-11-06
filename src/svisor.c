#include "amd64/cpu.h"
#include "bootstrap.h"
#include "container.h"
#include "heap.h"
#include "panic.h"
#include "types.h"
#include <string.h>
#include <svisor.h>
#include "scall.h"

static struct list_elem global_vm_list;
static int global_vm_num;
static int vm_next_id;
static kunit_bucket_t vm_bucket;
#define MAX_VMS 16
static int scheduled_vm_num;
static virtual_machine_t* scheduled_vms[MAX_VMS];


void svisor_init() {
    kunit_bucket_init(&vm_bucket, 0, sizeof(virtual_machine_t), 16);
    arch_init();
    scall_init();
}

virtual_machine_t *svisor_new_vm() {
    virtual_machine_t *vm = kunit_bucket_alloc(&vm_bucket);
    PANIC_IF(vm == NULL, "oh dear");
    memset(vm, 0, sizeof(*vm));

    list_push(&global_vm_list, &vm->global_list_elem);
    global_vm_num++;

    vm->id = vm_next_id++;

    vm_layer_init_vm(vm);

    return vm;
}

void svisor_remove_vm(virtual_machine_t *vm) {
    virtual_machine_t *self = curr_vm();
    PANIC_IF(self == vm, "no");

    irq_status_t old_irq = irq_store_and_disable();
    PANIC_IF(svisor_get_vm_by_id(vm->id) != vm, "removing an unmanaged vm");

    bool was_scheduled = false;
    for (int i = 0; i < scheduled_vm_num; i++) {
        if (scheduled_vms[i] == vm) {
            for (int j = i; j < scheduled_vm_num - 1; j++) {
                scheduled_vms[j] = scheduled_vms[j + 1];
            }
            was_scheduled = true;
            break;
        }
    }
    if (was_scheduled) {
        scheduled_vm_num--;
    }


    global_vm_num--;
    list_remove(&global_vm_list, &vm->global_list_elem);
    vm_layer_unload_vm(vm);
    kunit_bucket_free(&vm_bucket, vm);

    irq_restore(old_irq);
}

virtual_machine_t *svisor_get_vm_by_id(int id) {
    struct list_elem *vm_elem = global_vm_list.next;

    for (int i = 0; i < global_vm_num; i++) {
        PANIC_IF(vm_elem == NULL, "bruh");

        virtual_machine_t *vm = list_elem(virtual_machine_t, global_list_elem, vm_elem);
        if (vm->id == id) {
            return vm;
        }

        vm_elem = vm_elem->next;
    }

    return NULL;
}

void svisor_activate_vm(virtual_machine_t *vm) {
    irq_status_t old_irq = irq_store_and_disable();
    PANIC_IF(svisor_get_vm_by_id(vm->id) != vm, "activating an unmanaged vm");
    
    scheduled_vms[scheduled_vm_num] = vm;
    scheduled_vm_num++;

    irq_restore(old_irq);
}

void svisor_deactivate_vm(virtual_machine_t *vm) {
    irq_status_t old_irq = irq_store_and_disable();
    PANIC_IF(svisor_get_vm_by_id(vm->id) != vm, "deactivating an unmanaged vm");

    bool found = false;
    for (int i = 0; i < scheduled_vm_num; i++) {
        if (scheduled_vms[i] == vm) {
            for (int j = i; j < scheduled_vm_num - 1; j++) {
                scheduled_vms[j] = scheduled_vms[j + 1];
            }
            found = true;
            break;
        }
    }
    PANIC_IF(!found, "deactivating an inactive vm");
    scheduled_vm_num--;

    irq_restore(old_irq);
}

// call with irq disabled
virtual_machine_t *svisor_sched() {
    static int last_idx = 0;
    // int random_idx = rand() % scheduled_vm_num;
    // last_idx = random_idx;

    return scheduled_vms[(++last_idx) % scheduled_vm_num];
}