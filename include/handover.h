#ifndef __SVISOR_H_HANDOVER
#define __SVISOR_H_HANDOVER

#define HDOV_MEM_REG_USABLE 0x10
#define HDOV_MEM_REG_RESERVED 0x20

// #define HDOV_MEM_REG_CACHEABLE 0x100

typedef struct {
    u32 flag;

    size_t start;
    size_t size;
} handover_memory_region_t;

#ifdef __x86_64
#include "amd64/handover.h"
#endif

/*
 * contract (for amd64):
 * on handover, the code of svisor should begin at 0x69000
 * and there should be a linear map of physics memory from 0xffff888000000000
 */
typedef struct {
    u64 code_phys_addr;
    size_t code_size;

    /* contract: handover_memory_region_t[] should be in the ascending order of *start* address */
    handover_memory_region_t phys_regions[64];
    u32 phys_regions_num;

    handover_memory_region_t os_used_regions[512];
    u32 os_mem_regions_num;

    vcpu_snapshot_t snapshot;
} handover_t;

#endif