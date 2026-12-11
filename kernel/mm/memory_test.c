#include "memory_test.h"
#include "pmm.h"
#include "vmm.h"
#include "heap.h"

#define MEMORY_TEST_VIRTUAL 0xC0000000u

int memory_self_test(void)
{
    uint32_t first = pmm_alloc_page();
    uint32_t second = pmm_alloc_page();
    uint32_t physical;
    uint32_t mapped_physical;
    uint32_t remapped_physical;
    uint32_t flags;
    uint32_t *test_mapping = (uint32_t *)MEMORY_TEST_VIRTUAL;
    void *small;
    void *reusable;
    void *large;

    if (first == 0u || second == 0u || first == second ||
        (first & (PAGE_SIZE - 1u)) != 0u || (second & (PAGE_SIZE - 1u)) != 0u) {
        return 1;
    }
    if (pmm_free_page(first) != 0 || pmm_free_page(first) == 0) return 2;
    if (pmm_alloc_page() != first) return 3;
    if (pmm_free_page(first) != 0 || pmm_free_page(second) != 0) return 4;
    if (pmm_free_page(0u) == 0) return 5; /* Page zero and unallocated pages are reserved. */

    physical = pmm_alloc_page();
    if (physical == 0u) return 6;
    mapped_physical = physical;
    if (vmm_map_page(MEMORY_TEST_VIRTUAL + 1u, physical, VMM_PAGE_WRITABLE) == 0) return 7;
    if (vmm_map_page(MEMORY_TEST_VIRTUAL, physical,
                     VMM_PAGE_WRITABLE | VMM_PAGE_USER) != 0) return 8;
    if (vmm_map_page(MEMORY_TEST_VIRTUAL, physical, VMM_PAGE_WRITABLE) == 0) return 9;
    if (vmm_get_mapping(MEMORY_TEST_VIRTUAL + 4u, &physical, &flags) != 0 ||
        physical != mapped_physical + 4u ||
        (flags & (VMM_PAGE_PRESENT | VMM_PAGE_WRITABLE | VMM_PAGE_USER)) !=
        (VMM_PAGE_PRESENT | VMM_PAGE_WRITABLE | VMM_PAGE_USER)) return 10;
    *test_mapping = 0x51A0C0DEu;
    if (*test_mapping != 0x51A0C0DEu) return 11;
    if (vmm_unmap_page(MEMORY_TEST_VIRTUAL) != 0 ||
        vmm_get_mapping(MEMORY_TEST_VIRTUAL, 0, 0) == 0) return 12;
    if (vmm_unmap_page(MEMORY_TEST_VIRTUAL) == 0) return 13;
    remapped_physical = pmm_alloc_page();
    if (remapped_physical == 0u || remapped_physical == mapped_physical ||
        vmm_map_page(MEMORY_TEST_VIRTUAL, remapped_physical, VMM_PAGE_WRITABLE) != 0) return 14;
    *test_mapping = 0xA55A1234u;
    if (*test_mapping != 0xA55A1234u ||
        vmm_get_mapping(MEMORY_TEST_VIRTUAL, &physical, 0) != 0 ||
        physical != remapped_physical ||
        *(volatile uint32_t *)remapped_physical != 0xA55A1234u) return 15;
    if (vmm_unmap_page(MEMORY_TEST_VIRTUAL) != 0 ||
        pmm_free_page(mapped_physical) != 0 || pmm_free_page(remapped_physical) != 0) return 16;

    small = kmalloc(1u);
    reusable = kmalloc(128u);
    large = kmalloc(6000u); /* Requires multiple heap pages. */
    if (small == 0 || reusable == 0 || large == 0 ||
        ((uint32_t)small & 15u) != 0u || ((uint32_t)reusable & 15u) != 0u ||
        ((uint32_t)large & 15u) != 0u) return 17;
    *(uint32_t *)small = 0x12345678u;
    *(uint32_t *)large = 0x87654321u;
    if (*(uint32_t *)small != 0x12345678u || *(uint32_t *)large != 0x87654321u) return 18;
    if (kfree(reusable) != 0 || kfree(reusable) == 0) return 19;
    if (kmalloc(128u) != reusable) return 20;
    if (kfree(small) != 0 || kfree(large) != 0 || kfree(reusable) != 0) return 21;
    if (kfree((void *)0xC1000000u) == 0 || kmalloc(0u) != 0 ||
        kmalloc(0xFFFFFFF0u) != 0) return 22;

    return 0;
}
