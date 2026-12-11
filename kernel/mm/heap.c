#include "heap.h"
#include "pmm.h"
#include "vmm.h"

#define HEAP_BLOCK_MAGIC 0x48454150u
#define HEAP_ALIGNMENT 16u
#define HEAP_HEADER_SIZE 16u

struct heap_block {
    uint32_t size;       /* Total block size including this header. */
    uint32_t magic;
    struct heap_block *next;
    uint32_t is_free;
};

_Static_assert(sizeof(struct heap_block) == HEAP_HEADER_SIZE,
               "heap block header must preserve 16-byte payload alignment");

static struct heap_block *heap_first;
static uint32_t heap_start;
static uint32_t heap_limit;
static uint32_t heap_end;

static uint32_t align_size(uint32_t size)
{
    return (size + (HEAP_ALIGNMENT - 1u)) & ~(HEAP_ALIGNMENT - 1u);
}

int heap_init(uint32_t start, uint32_t limit)
{
    if ((start & (PAGE_SIZE - 1u)) != 0u || (limit & (PAGE_SIZE - 1u)) != 0u ||
        limit <= start || limit - start > 0x01000000u) {
        return -1;
    }
    heap_first = 0;
    heap_start = start;
    heap_limit = limit;
    heap_end = start;
    return 0;
}

static int grow_heap(void)
{
    uint32_t physical;
    struct heap_block *block;
    struct heap_block *last;

    if (heap_end > heap_limit || heap_limit - heap_end < PAGE_SIZE) return -1;
    physical = pmm_alloc_page();
    if (physical == 0u) return -1;
    if (vmm_map_page(heap_end, physical, VMM_PAGE_WRITABLE) != 0) {
        (void)pmm_free_page(physical);
        return -1;
    }
    block = (struct heap_block *)heap_end;
    block->size = PAGE_SIZE;
    block->magic = HEAP_BLOCK_MAGIC;
    block->next = 0;
    block->is_free = 1u;
    heap_end += PAGE_SIZE;

    if (heap_first == 0) {
        heap_first = block;
    } else {
        last = heap_first;
        while (last->next != 0) last = last->next;
        if (last->is_free && (uint32_t)last + last->size == (uint32_t)block) {
            last->size += PAGE_SIZE;
            return 0;
        }
        last->next = block;
    }
    return 0;
}

void *kmalloc(size_t requested_size)
{
    uint32_t size;

    if (requested_size == 0u || requested_size > 0xFFFFFFFFu - HEAP_HEADER_SIZE - HEAP_ALIGNMENT) {
        return 0;
    }
    size = align_size((uint32_t)requested_size);
    if (size > heap_limit - heap_start - HEAP_HEADER_SIZE) return 0;

    for (;;) {
        struct heap_block *block = heap_first;
        while (block != 0) {
            if (block->magic != HEAP_BLOCK_MAGIC) return 0;
            if (block->is_free && block->size >= size + HEAP_HEADER_SIZE) {
                uint32_t remainder = block->size - size - HEAP_HEADER_SIZE;
                if (remainder >= HEAP_HEADER_SIZE + HEAP_ALIGNMENT) {
                    struct heap_block *split = (struct heap_block *)
                        ((uint32_t)block + HEAP_HEADER_SIZE + size);
                    split->size = remainder;
                    split->magic = HEAP_BLOCK_MAGIC;
                    split->next = block->next;
                    split->is_free = 1u;
                    block->next = split;
                    block->size = size + HEAP_HEADER_SIZE;
                }
                block->is_free = 0u;
                return (void *)((uint32_t)block + HEAP_HEADER_SIZE);
            }
            block = block->next;
        }
        if (grow_heap() != 0) return 0;
    }
}

int kfree(void *pointer)
{
    struct heap_block *block = heap_first;
    struct heap_block *previous = 0;
    uint32_t address = (uint32_t)pointer;

    if (pointer == 0 || (address & (HEAP_ALIGNMENT - 1u)) != 0u) return -1;
    while (block != 0) {
        if ((uint32_t)block + HEAP_HEADER_SIZE == address) {
            if (block->magic != HEAP_BLOCK_MAGIC || block->is_free) return -1;
            block->is_free = 1u;
            if (block->next != 0 && block->next->magic == HEAP_BLOCK_MAGIC &&
                block->next->is_free &&
                (uint32_t)block + block->size == (uint32_t)block->next) {
                block->size += block->next->size;
                block->next = block->next->next;
            }
            if (previous != 0 && previous->is_free &&
                (uint32_t)previous + previous->size == (uint32_t)block) {
                previous->size += block->size;
                previous->next = block->next;
            }
            return 0;
        }
        previous = block;
        block = block->next;
    }
    return -1;
}

uint32_t heap_get_start(void) { return heap_start; }
uint32_t heap_get_size(void) { return heap_end - heap_start; }
