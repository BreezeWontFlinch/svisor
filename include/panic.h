#ifndef __SVISOR_H_PANIC
#define __SVISOR_H_PANIC

void panic(char const *msg);

#define PANIC_IF(cond, msg) if (cond) panic(msg)

#endif