#include "amd64/mem.h"
#include "heap.h"
#include "pmem.h"
#include "svisor.h"
#include <amd64/ept.h>
#include <mem.h>
#include <panic.h>
#include <string.h>

static kunit_bucket_t ept_bucket;
static page_t *alloc_ept_page() {
    void *v = kunit_bucket_alloc(&ept_bucket);
    if (v == NULL) return NULL;
    return VIRT_TO_PAGE(v);
}

void vm_layer_map(virtual_machine_t *vm, size_t gpa, size_t hpa, size_t size, u32 perms) {
    page_table_builder_t builder = {
        .pml4_start = vm->vm_layer_private.ept_base,
        .alloc = &alloc_ept_page
    };
    
    ept_map_linear(&builder, gpa, hpa, size, perms);
}

void ept_init() {
    kunit_bucket_init(&ept_bucket,
        KUNIT_BUCK_ALWAYS_ALLOC_FIRST_FREE | KUNIT_BUCK_DISABLE_AUTOMATIC_FILLING,
        0x1000, 0x800);
    kunit_bucket_fill(&ept_bucket);
}

bool vm_layer_get_hpa(virtual_machine_t *vm, size_t gpa, size_t *out_hpa) {
    return translate_gpa_to_hpa(VIRT_TO_PHYS(vm->vm_layer_private.ept_base), gpa, out_hpa);
}