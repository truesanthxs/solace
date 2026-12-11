#ifndef SOLACE_VMM_H
#define SOLACE_VMM_H

#include "types.h"

#define VMM_PAGE_PRESENT  0x001u
#define VMM_PAGE_WRITABLE 0x002u
#define VMM_PAGE_USER     0x004u
#define VMM_PAGE_FLAGS    0xFFFu

int vmm_init(void);
int vmm_enable_paging(void);
int vmm_map_page(uint32_t virtual_address, uint32_t physical_address, uint32_t flags);
int vmm_unmap_page(uint32_t virtual_address);
int vmm_get_mapping(uint32_t virtual_address, uint32_t *physical_address, uint32_t *flags);
uint32_t vmm_get_page_directory(void);

#endif
