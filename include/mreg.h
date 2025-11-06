#ifndef __SVISOR_H_MEM_REG
#define __SVISOR_H_MEM_REG

#include "types.h"
#define MEM_REG_USABLE 0x10
#define MEM_REG_RESERVED 0x20

// #define MEM_REG_CACHEABLE 0x100

typedef struct {
    u32 flag;

    size_t start;
    size_t size;
} memory_region_t;

extern memory_region_t *mem_regs;
extern int mem_regs_num;

#define MAX_MANAGED_REGIONS 256

typedef struct {
    memory_region_t regions[MAX_MANAGED_REGIONS];
    u32 count;
} region_manager_t;

void region_manager_init(region_manager_t *rm);

void region_manager_add(region_manager_t *rm, u64 start, u64 size, u32 flag);

// Subtracts (removes) a memory region from the manager. May split existing regions.
void region_manager_subtract(region_manager_t *rm, u64 start, u64 size);

// Finds the first region that is at least `min_size` large and returns its starting address.
// The found region is NOT removed.
u64 region_manager_find_first_fit(region_manager_t *rm, u64 min_size, u64 alignment);

#define for_each_region(rm, reg) for (int reg_idx = 0; reg = &(rm)->regions[reg_idx], reg_idx < (rm)->count; reg_idx++)

#endif