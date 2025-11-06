#ifndef __SVISOR_H_STRING
#define __SVISOR_H_STRING

#include <types.h>

void *memcpy(void *restrict dest, const void *restrict src, size_t n);

void *memset(void *, int, unsigned long);

void *memmove(void *dst, const void *src, size_t n);

#endif