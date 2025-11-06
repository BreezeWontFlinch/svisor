#include <mreg.h>
#include <panic.h>
#include <string.h>

void region_manager_init(region_manager_t *rm) {
    memset(rm, 0, sizeof(*rm));
}

void region_manager_add(region_manager_t *rm, u64 start, u64 size, u32 flag) {
    PANIC_IF(rm->count >= MAX_MANAGED_REGIONS, ".");
    rm->regions[rm->count].start = start;
    rm->regions[rm->count].size = size;
    rm->regions[rm->count].flag = flag;
    rm->count++;
}

void region_manager_subtract(region_manager_t *rm, u64 start, u64 size) {
    u64 sub_end = start + size;

    for (u32 i = 0; i < rm->count; ) {
        memory_region_t *reg = &rm->regions[i];
        u64 reg_end = reg->start + reg->size;

        if (sub_end <= reg->start || start >= reg_end) {
            i++;
            continue;
        }

        if (start <= reg->start && sub_end >= reg_end) {
            memmove(&rm->regions[i], &rm->regions[i + 1], (rm->count - i - 1) * sizeof(memory_region_t));
            rm->count--;
            continue;
        }

        if (start > reg->start && sub_end < reg_end) {
            PANIC_IF(rm->count >= MAX_MANAGED_REGIONS, ".");
            memmove(&rm->regions[i + 2], &rm->regions[i + 1], (rm->count - i - 1) * sizeof(memory_region_t));
            
            rm->regions[i + 1].start = sub_end;
            rm->regions[i + 1].size = reg_end - sub_end;
            rm->regions[i + 1].flag = reg->flag;
            
            reg->size = start - reg->start;
            
            rm->count++;
            i += 2;
            continue;
        }

        if (start <= reg->start && sub_end < reg_end) {
            reg->size = reg_end - sub_end;
            reg->start = sub_end;
        }
        else if (start > reg->start && sub_end >= reg_end) {
            reg->size = start - reg->start;
        }
        
        i++;
    }
}

u64 region_manager_find_first_fit(region_manager_t *rm, u64 min_size, u64 alignment) {
    for (u32 i = 0; i < rm->count; i++) {
        u64 start = rm->regions[i].start;
        u64 end = start + rm->regions[i].size;

        u64 aligned_start = (start + alignment - 1) & ~(alignment - 1);
        
        if (aligned_start + min_size <= end) {
            return aligned_start;
        }
    }
    return -1;
}