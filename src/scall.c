#include "heap.h"
#include "mem.h"
#include "panic.h"
#include "svisor.h"
#include "types.h"
#include <scall.h>

static kunit_bucket_t snapshot_bucket;
static struct list_elem snapshot_list;

typedef struct {
    struct list_elem elem;

    int id;

    int vm_id;

    vcpu_snapshot_t snapshot;
} managed_vcpu_snapshot_t;
static int snapshot_next_id;

void scall_init() {
    kunit_bucket_init(&snapshot_bucket, 0, sizeof(managed_vcpu_snapshot_t), 16);
}

static managed_vcpu_snapshot_t *find_snapshot_by_id(int id) {
    struct list_elem *elem = snapshot_list.next;

    while (elem != NULL) {
        managed_vcpu_snapshot_t *snapshot = list_elem(managed_vcpu_snapshot_t, elem, elem);

        if (snapshot->id == id) return snapshot;

        elem = elem->next;
    }

    return NULL;
}

/* we will be freezing rogue guests to prevent them from interfering with the victim guest */
u32 svisor_cmd_from_vm(virtual_machine_t *vm, vm_command_t *cmd) {
    switch (cmd->type) {
        case VM_CMD_SNAPSHOT_CREATE_FROM_SCRATCH:{
            managed_vcpu_snapshot_t *snapshot = kunit_bucket_alloc(&snapshot_bucket);
            PANIC_IF(snapshot == NULL, "oom");

            if (!vm_layer_copy_from_vm(vm, &snapshot->snapshot, cmd->snapshot_create.src, sizeof(vcpu_snapshot_t))) {
                kunit_bucket_free(&snapshot_bucket, snapshot);
                panic("buggy guest");
            }
            snapshot->id = snapshot_next_id++;
            snapshot->vm_id = cmd->snapshot_create.vm_id;
            list_push(&snapshot_list, &snapshot->elem);

            return snapshot->id;
        }

        case VM_CMD_SNAPSHOT_CAPTURE:{
            virtual_machine_t *snapshot_vm = svisor_get_vm_by_id(cmd->vm_op.vm_id);
            PANIC_IF(snapshot_vm == NULL, "freezing a buggy guest");

            managed_vcpu_snapshot_t *snapshot = kunit_bucket_alloc(&snapshot_bucket);
            if (snapshot == NULL) return SVISOR_CMD_RET_FAILURE;

            vm_layer_capture_snapshot(snapshot_vm, &snapshot->snapshot);
            snapshot->id = snapshot_next_id++;
            snapshot->vm_id = snapshot_vm->id;
            list_push(&snapshot_list, &snapshot->elem);

            return snapshot->id;
        }

        case VM_CMD_SNAPSHOT_REMOVE:{
            managed_vcpu_snapshot_t *snapshot = find_snapshot_by_id(cmd->snapshot_op.snapshot_id);

            PANIC_IF(snapshot == NULL, "freezing a buggy guest");

            list_remove(&snapshot_list, &snapshot->elem);
            kunit_bucket_free(&snapshot_bucket, snapshot);
            return SVISOR_CMD_RET_SUCCESS;
        }

        case VM_CMD_SNAPSHOT_APPLY:{
            managed_vcpu_snapshot_t *snapshot = find_snapshot_by_id(cmd->snapshot_op.snapshot_id);
            PANIC_IF(snapshot == NULL, "freezing a buggy guest");

            virtual_machine_t *snapshot_vm = svisor_get_vm_by_id(snapshot->vm_id);
            PANIC_IF(snapshot_vm == NULL, "freezing a buggy guest");

            vm_layer_apply_snapshot(snapshot_vm, &snapshot->snapshot);

            if (snapshot_vm == vm) {
                return SVISOR_CMD_RET_NO_VAL;
            } else {
                return SVISOR_CMD_RET_SUCCESS;
            }
        }

        case VM_CMD_SNAPSHOT_FETCH:{
            managed_vcpu_snapshot_t *snapshot = find_snapshot_by_id(cmd->snapshot_mem_op.snapshot_id);

            PANIC_IF(snapshot == NULL, "freezing a buggy guest");

            PANIC_IF(!vm_layer_copy_to_vm(vm, cmd->snapshot_mem_op.addr, &snapshot->snapshot, sizeof(vcpu_snapshot_t)), "buggy guest");

            return SVISOR_CMD_RET_SUCCESS;
        }

        case VM_CMD_SNAPSHOT_WRITE:{
            managed_vcpu_snapshot_t *snapshot = find_snapshot_by_id(cmd->snapshot_mem_op.snapshot_id);

            PANIC_IF(snapshot == NULL, "freezing a buggy guest");

            PANIC_IF(!vm_layer_copy_from_vm(vm, &snapshot->snapshot, cmd->snapshot_mem_op.addr, sizeof(vcpu_snapshot_t)), "buggy guest");

            return SVISOR_CMD_RET_SUCCESS;
        }

        case VM_CMD_VM_CREATE:{
            virtual_machine_t *new_vm = svisor_new_vm();

            PANIC_IF(new_vm == NULL, "freezing a buggy guest");

            return new_vm->id;
        }

        case VM_CMD_VM_ACTIVATE:{
            virtual_machine_t *new_vm = svisor_get_vm_by_id(cmd->vm_op.vm_id);
            PANIC_IF(new_vm == NULL, "freezing a buggy guest");

            svisor_activate_vm(new_vm);
            return SVISOR_CMD_RET_SUCCESS;
        }

        case VM_CMD_VM_DEACTIVATE:{
            virtual_machine_t *new_vm = svisor_get_vm_by_id(cmd->vm_op.vm_id);
            PANIC_IF(new_vm == NULL, "freezing a buggy guest");

            svisor_deactivate_vm(new_vm);
            return SVISOR_CMD_RET_SUCCESS;
        }

        case VM_CMD_VM_REMOVE:{
            virtual_machine_t *new_vm = svisor_get_vm_by_id(cmd->vm_op.vm_id);
            PANIC_IF(new_vm == NULL, "freezing a buggy guest");

            svisor_remove_vm(new_vm);
            return SVISOR_CMD_RET_SUCCESS;
        }

        case VM_CMD_VM_MAP:{
            PANIC_IF((((cmd->vm_map.self_gpa) & (PAGE_SIZE-1)) != 0 || 
                ((cmd->vm_map.target_gpa) & (PAGE_SIZE-1)) != 0 ||
                ((cmd->vm_map.sz) & (PAGE_SIZE-1)) != 0), "buggy guest");

            virtual_machine_t *new_vm = svisor_get_vm_by_id(cmd->vm_map.vm_id);
            PANIC_IF(new_vm == NULL, "freezing a buggy guest");

            size_t page_num = cmd->vm_map.sz / PAGE_SIZE;
            size_t hpa;

            for (size_t i = 0; i < page_num; i++) {
                PANIC_IF(!vm_layer_get_hpa(vm, cmd->vm_map.self_gpa + i * PAGE_SIZE, &hpa), "you are buggy, and im freezing you");

                vm_layer_map(new_vm, cmd->vm_map.target_gpa + i * PAGE_SIZE, hpa, PAGE_SIZE, MEM_MAP_EXECUTABLE | MEM_MAP_WRITABLE | MEM_MAP_READABLE);
            }

            return SVISOR_CMD_RET_SUCCESS;
        }
    }

    return SVISOR_CMD_RET_FAILURE;
}