#ifndef __SVISOR_H_SCALL
#define __SVISOR_H_SCALL

#include "svisor.h"
#include "types.h"
typedef struct {
    enum {
        VM_CMD_SNAPSHOT_CREATE_FROM_SCRATCH, VM_CMD_SNAPSHOT_REMOVE, 
        VM_CMD_SNAPSHOT_APPLY, VM_CMD_SNAPSHOT_CAPTURE, VM_CMD_SNAPSHOT_FETCH, VM_CMD_SNAPSHOT_WRITE,

        VM_CMD_VM_CREATE, VM_CMD_VM_REMOVE, VM_CMD_VM_ACTIVATE, VM_CMD_VM_DEACTIVATE, VM_CMD_VM_MAP,
    } type;

    union {
        struct {
            int vm_id;

            vm_addr_t src;
        } snapshot_create;

        struct {
            int vm_id;
            int snapshot_id;
            
            vm_addr_t addr;
        } snapshot_mem_op;

        struct {
            int snapshot_id;
        } snapshot_op;

        struct {
            int vm_id;
        } vm_op;

        struct {
            int vm_id;

            size_t self_gpa;
            size_t target_gpa;
            size_t sz;
        } vm_map;
    };
} vm_command_t;

#define SVISOR_CMD_RET_NO_VAL -69
#define SVISOR_CMD_RET_SUCCESS 0
#define SVISOR_CMD_RET_FAILURE -1

u32 svisor_cmd_from_vm(virtual_machine_t *vm, vm_command_t *cmd);

void scall_init();

#endif