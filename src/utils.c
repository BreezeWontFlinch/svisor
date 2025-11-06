#include "panic.h"
#include <string.h>

void *memcpy(void *restrict dest, const void *restrict src, size_t n) {
    unsigned char *d = dest;
    const unsigned char *s = src;
    while (n--) {
        *d++ = *s++;
    }
    return dest;
}

void *memset(void *s, int c, size_t n) {
    unsigned char *p = s;
    while (n--) {
        *p++ = (unsigned char)c;
    }
    return s;
}

void *memmove(void *dest, const void *src, size_t n) {
    if (n == 0 || dest == src) return dest;

    unsigned char *d = (unsigned char *)dest;
    const unsigned char *s = (const unsigned char *)src;

    const size_t WORD = sizeof(size_t);

    if (d < s) {
        /* non-overlapping or forward-safe: copy low->high */
        while (n >= WORD) {
            size_t tmp;
            memcpy(&tmp, s, WORD); 
            memcpy(d, &tmp, WORD);
            s += WORD;
            d += WORD;
            n -= WORD;
        }
        while (n--) {
            *d++ = *s++;
        }
    } else {
        /* overlapping regions where dest > src: copy high->low */
        s += n;
        d += n;
        while (n >= WORD) {
            s -= WORD;
            d -= WORD;
            size_t tmp;
            memcpy(&tmp, s, WORD);
            memcpy(d, &tmp, WORD);
            n -= WORD;
        }
        while (n--) {
            *--d = *--s;
        }
    }

    return dest;
}

void panic(const char *msg) {
    while(1) {}
}