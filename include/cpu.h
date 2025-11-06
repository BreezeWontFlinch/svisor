#ifndef __SVISOR_H_CPU
#define __SVISOR_H_CPU

struct irq_status;
typedef struct irq_status irq_status_t;

static inline void irq_enable();
static inline void irq_disable();

static inline irq_status_t irq_store_and_disable();
static inline void irq_restore(irq_status_t irq);

#ifdef __x86_64
#include <amd64/cpu.h>
#endif

#endif