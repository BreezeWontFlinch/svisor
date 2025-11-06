#ifndef __SVISOR_H_BOOTSTRAP
#define __SVISOR_H_BOOTSTRAP

#include "svisor.h"
#include <types.h>
#include <handover.h>
void arch_handover(handover_t *handover);

void svisor_second_handover(handover_t *handover);

void arch_init();

void arch_populate_victim_context(virtual_machine_t *vm, handover_t *handover);

#endif