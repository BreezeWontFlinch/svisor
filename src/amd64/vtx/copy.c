#include "amd64/cpu.h"
#include "amd64/intrinsics.h"
#include "mem.h"
#include "svisor.h"
#include <string.h>

bool vm_layer_copy_from_vm(virtual_machine_t *vm, void *dst, vm_addr_t src, size_t sz) {
    irq_status_t old_irq;
    store_irq_and_vmptrld(old_irq, VIRT_TO_PHYS(vm->vm_layer_private.vmcs_virt));

    u64 eptp = vmread(EPT_POINTER);
    u64 guest_cr3 = 0;

    if (src.type == VM_ADDR_VIRT) {
        guest_cr3 = vmread(GUEST_CR3);
    }

    size_t bytes_copied = 0;
    while (bytes_copied < sz) {
        u64 current_guest_addr = src.val + bytes_copied;
        u64 hpa;
        bool translated;

        if (src.type == VM_ADDR_VIRT) {
            translated = translate_gva_to_hpa(guest_cr3, eptp, current_guest_addr, &hpa);
        } else { // VM_ADDR_PHYS
            translated = translate_gpa_to_hpa(eptp, current_guest_addr, &hpa);
        }

        if (!translated) {
            irq_restore(old_irq);
            return false;
        }

        u64 offset_in_page = current_guest_addr & (PAGE_SIZE - 1);
        size_t chunk_size = PAGE_SIZE - offset_in_page;
        if (chunk_size > sz - bytes_copied) {
            chunk_size = sz - bytes_copied;
        }

        void *host_src_addr = PHYS_TO_VIRT(hpa);
        memcpy((u8*)dst + bytes_copied, host_src_addr, chunk_size);

        bytes_copied += chunk_size;
    }

    irq_restore(old_irq);
    return true;
}

bool vm_layer_copy_to_vm(virtual_machine_t *vm, vm_addr_t dst, void* src, size_t sz) {
    irq_status_t old_irq;
    store_irq_and_vmptrld(old_irq, VIRT_TO_PHYS(vm->vm_layer_private.vmcs_virt));

    u64 eptp = vmread(EPT_POINTER);
    u64 guest_cr3 = 0;

    if (dst.type == VM_ADDR_VIRT) {
        guest_cr3 = vmread(GUEST_CR3);
    }

    size_t bytes_copied = 0;
    while (bytes_copied < sz) {
        u64 current_guest_addr = dst.val + bytes_copied;
        u64 hpa;
        bool translated;

        if (dst.type == VM_ADDR_VIRT) {
            translated = translate_gva_to_hpa(guest_cr3, eptp, current_guest_addr, &hpa);
        } else { // VM_ADDR_PHYS
            translated = translate_gpa_to_hpa(eptp, current_guest_addr, &hpa);
        }

        if (!translated) {
            irq_restore(old_irq);
            return false;
        }

        u64 offset_in_page = current_guest_addr & (PAGE_SIZE - 1);
        size_t chunk_size = PAGE_SIZE - offset_in_page;
        if (chunk_size > sz - bytes_copied) {
            chunk_size = sz - bytes_copied;
        }

        void *host_dst_addr = PHYS_TO_VIRT(hpa);
        memcpy(host_dst_addr, (const u8*)src + bytes_copied, chunk_size);

        bytes_copied += chunk_size;
    }

    irq_restore(old_irq);
    return true;
}