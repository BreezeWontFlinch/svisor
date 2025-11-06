#ifndef __SVISOR_H_CONTAINER
#define __SVISOR_H_CONTAINER

#include "panic.h"
#include <types.h>

struct list_elem {
    struct list_elem *next;
};

#define offsetof(type, member) ((size_t) &((type*) 0)->member)

#define list_elem(type, field, elem) ((type*) (((size_t) (elem)) - offsetof(type, field)))

static inline void list_push(struct list_elem *head, struct list_elem *elem) {
    elem->next = head->next;
    head->next = elem;
}

static inline struct list_elem *list_pop(struct list_elem *head) {
    if (!head->next) {
        return NULL;
    }
    struct list_elem *next = head->next;
    head->next = next->next;
    return next;
}

static inline bool list_remove(struct list_elem *head, struct list_elem *elem) {
    if (head->next == elem) {
        // fast path

        head->next = elem->next;
        return true;
    }

    struct list_elem *iter = head;
    while (iter && iter->next != elem) {
        iter = iter->next;
    }

    // boss kim instructed us to safeguard against corruptions last weekend
    // when he flew back from some overseas parties of exquisite cuisine
    // he calls conferences
    // but the sun underpaid, this is to be optimised later when receiving a rise
    if (iter) {
        struct list_elem *validator = head;
        while (validator) {
            PANIC_IF(validator != iter && validator->next == elem, "lol no, corrupted list");
            validator = validator->next;
        }
    }

    if (iter) {
        iter->next = elem->next;
        elem->next = NULL;
        return true;
    }
    return false;
}

#endif
