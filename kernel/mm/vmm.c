#include "vmm.h"
#include "pmm.h"
#include "paging.h"

#define PAGE_TABLE_ENTRIES 1024u
#define PAGE_DIRECTORY_ENTRIES 1024u
#define BOOTSTRAP_IDENTITY_LIMIT 0x01000000u
#define PAGE_ADDRESS_MASK 0xFFFFF000u
#define PAGE_FLAG_MASK 0x00000FFFu
#define PAGING_STRUCTURE_LIMIT 0x01000000u

static uint32_t *page_directory;
static uint32_t page_directory_physical;
static int paging_enabled;

static void clear_page(uint32_t *page)
{
    uint32_t index;
    for (index = 0; index < PAGE_TABLE_ENTRIES; ++index) page[index] = 0u;
}

static uint32_t *get_page_table(uint32_t directory_index, int create, uint32_t flags)
{
    uint32_t entry = page_directory[directory_index];
    uint32_t *table;

    if ((entry & VMM_PAGE_PRESENT) != 0u) {
        if ((flags & VMM_PAGE_USER) != 0u) {
            page_directory[directory_index] |= VMM_PAGE_USER;
        }
        return (uint32_t *)(entry & PAGE_ADDRESS_MASK);
    }
    if (!create) return 0;

    entry = pmm_alloc_page_below(PAGING_STRUCTURE_LIMIT);
    if (entry == 0u) return 0;
    table = (uint32_t *)entry; /* Bootstrap identity map keeps low PMM pages addressable. */
    clear_page(table);
    page_directory[directory_index] = entry | VMM_PAGE_PRESENT | VMM_PAGE_WRITABLE;
    if ((flags & VMM_PAGE_USER) != 0u) page_directory[directory_index] |= VMM_PAGE_USER;
    return table;
}

int vmm_init(void)
{
    uint32_t address;
    uint32_t directory_index;

    page_directory_physical = pmm_alloc_page_below(PAGING_STRUCTURE_LIMIT);
    if (page_directory_physical == 0u) return -1;
    page_directory = (uint32_t *)page_directory_physical;
    clear_page(page_directory);

    /* Identity-map low memory through 16 MiB, except page zero, for boot, kernel,
       stack, VGA, E820 data, and low physical paging structures. */
    for (address = PAGE_SIZE; address < BOOTSTRAP_IDENTITY_LIMIT; address += PAGE_SIZE) {
        if (vmm_map_page(address, address, VMM_PAGE_WRITABLE) != 0) return -1;
    }
    for (directory_index = 0; directory_index < PAGE_DIRECTORY_ENTRIES; ++directory_index) {
        if ((page_directory[directory_index] & VMM_PAGE_PRESENT) != 0u &&
            (page_directory[directory_index] & PAGE_ADDRESS_MASK) >= PAGING_STRUCTURE_LIMIT) {
            return -1;
        }
    }
    return 0;
}

int vmm_enable_paging(void)
{
    if (page_directory == 0 || (page_directory_physical & (PAGE_SIZE - 1u)) != 0u) {
        return -1;
    }
    paging_load_and_enable(page_directory_physical);
    paging_enabled = 1;
    return paging_is_enabled() ? 0 : -1;
}

int vmm_map_page(uint32_t virtual_address, uint32_t physical_address, uint32_t flags)
{
    uint32_t directory_index;
    uint32_t table_index;
    uint32_t *table;
    uint32_t entry;

    if (page_directory == 0 || (virtual_address & (PAGE_SIZE - 1u)) != 0u ||
        (physical_address & (PAGE_SIZE - 1u)) != 0u ||
        (physical_address & PAGE_ADDRESS_MASK) != physical_address ||
        (flags & ~(VMM_PAGE_WRITABLE | VMM_PAGE_USER)) != 0u) {
        return -1;
    }
    directory_index = virtual_address >> 22;
    table_index = (virtual_address >> 12) & 0x3FFu;
    table = get_page_table(directory_index, 1, flags);
    if (table == 0) return -1;
    entry = table[table_index];
    if ((entry & VMM_PAGE_PRESENT) != 0u) return -2;
    table[table_index] = physical_address | (flags & PAGE_FLAG_MASK) |
                         VMM_PAGE_PRESENT;
    if ((flags & VMM_PAGE_USER) != 0u) {
        page_directory[directory_index] |= VMM_PAGE_USER;
    }
    if (paging_enabled) paging_invalidate_page(virtual_address);
    return 0;
}

int vmm_unmap_page(uint32_t virtual_address)
{
    uint32_t directory_index;
    uint32_t table_index;
    uint32_t *table;

    if (page_directory == 0 || (virtual_address & (PAGE_SIZE - 1u)) != 0u) return -1;
    directory_index = virtual_address >> 22;
    table_index = (virtual_address >> 12) & 0x3FFu;
    table = get_page_table(directory_index, 0, 0u);
    if (table == 0 || (table[table_index] & VMM_PAGE_PRESENT) == 0u) return -1;
    table[table_index] = 0u;
    if (paging_enabled) paging_invalidate_page(virtual_address);
    return 0;
}

int vmm_get_mapping(uint32_t virtual_address, uint32_t *physical_address, uint32_t *flags)
{
    uint32_t directory_index = virtual_address >> 22;
    uint32_t table_index = (virtual_address >> 12) & 0x3FFu;
    uint32_t *table = get_page_table(directory_index, 0, 0u);
    uint32_t entry;

    if (table == 0) return -1;
    entry = table[table_index];
    if ((entry & VMM_PAGE_PRESENT) == 0u) return -1;
    if (physical_address != 0) {
        *physical_address = (entry & PAGE_ADDRESS_MASK) |
                            (virtual_address & (PAGE_SIZE - 1u));
    }
    if (flags != 0) *flags = entry & PAGE_FLAG_MASK;
    return 0;
}

uint32_t vmm_get_page_directory(void)
{
    return page_directory_physical;
}
