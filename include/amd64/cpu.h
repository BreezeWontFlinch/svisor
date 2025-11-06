#ifndef __SVISOR_H_AMD64_CPU
#define __SVISOR_H_AMD64_CPU

#include "types.h"
typedef struct {
    u64 r12, r13, r14, r15, rbx, rsp, rbp;

    u64 rax, rcx, rdx, rdi, rsi, r8, r9, r10, r11, rip, rflags;
} cpu_context_t;

struct irq_status {
    u64 flags;
};

typedef struct irq_status irq_status_t;

static inline void irq_enable() {
    asm volatile ("sti");
}

static inline void irq_disable() {
    asm volatile ("cli");
}

static inline irq_status_t irq_store_and_disable() {
    unsigned long flags;

    asm volatile (
        "pushfq \n\t"
        "pop %0   \n\t"
        "cli"
        : "=r"(flags)
        : // no inputs
        : "memory"
    );

    return (irq_status_t) { .flags = flags };
}
static inline void irq_restore(irq_status_t irq) {
    asm volatile (
        "push %0 \n\t"
        "popfq"
        : // no outputs
        : "r"(irq.flags)
        : "memory", "cc"
    );
}

#define curr_vm() ({ \
    virtual_machine_t *ptr; \
    asm ("mov %%rsp, %0; and $-4096, %0; mov 0xff0(%0), %0;" : "=r" (ptr) : : "memory"); \
    ptr; \
})

#endif