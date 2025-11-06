#ifndef __SVISOR_H_MEM
#define __SVISOR_H_MEM

#include <pmem.h>
#include <heap.h>

#define PHYS_TO_PAGE(phys) (phys_pages + ((phys) / PAGE_SIZE))

#define PFN_TO_PAGE(pfn) (phys_pages + (pfn))

#define PAGE_TO_PFN(page) ((size_t) ((page) - phys_pages))

#define PAGE_TO_PHYS(page) (((size_t) ((page) - phys_pages)) * PAGE_SIZE)

#define PAGE_TO_VIRT(page) (PHYS_MEM_LINEAR_MAP + PAGE_SIZE * PAGE_TO_PFN(page))

#define VIRT_TO_PAGE(virt) (phys_pages + (((virt) - PHYS_MEM_LINEAR_MAP) / PAGE_SIZE))

#define VIRT_TO_PHYS(virt) (PAGE_TO_PHYS(VIRT_TO_PAGE(virt)))

#define PFN_TO_VIRT(pfn) PAGE_TO_VIRT(PFN_TO_PAGE(pfn))

#define PHYS_TO_VIRT(phys) ((void*) ((char*) (PAGE_TO_VIRT(PHYS_TO_PAGE(phys))) + ((size_t) (phys) & (PAGE_SIZE - 1))))

extern size_t phys_pages_num;

#define MEM_MAP_WRITABLE 0x01
#define MEM_MAP_READABLE 0x02
#define MEM_MAP_EXECUTABLE 0x04

#define MEM_MAP_CACHEABLE 0x10

#ifdef __x86_64

#include <amd64/mem.h>

#endif


#endif