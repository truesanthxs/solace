#ifndef SOLACE_HEAP_H
#define SOLACE_HEAP_H

#include "types.h"

#define KERNEL_HEAP_BASE 0xD0000000u
#define KERNEL_HEAP_LIMIT 0xD0100000u

int heap_init(uint32_t start, uint32_t limit);
void *kmalloc(size_t size);
int kfree(void *pointer);
uint32_t heap_get_start(void);
uint32_t heap_get_size(void);

#endif
