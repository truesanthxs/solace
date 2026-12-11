#ifndef SOLACE_PMM_H
#define SOLACE_PMM_H

#include "types.h"
#include "boot_info.h"

#define PAGE_SIZE 4096u
#define PMM_MAX_FRAMES 1048576u /* Non-PAE i386 can address 4 GiB. */

int pmm_init(const struct boot_info *boot_info);
uint32_t pmm_alloc_page(void);
uint32_t pmm_alloc_page_below(uint32_t exclusive_limit);
int pmm_free_page(uint32_t physical_address);
int pmm_reserve_range(uint32_t start, uint32_t length);
uint32_t pmm_get_total_pages(void);
uint32_t pmm_get_free_pages(void);
uint32_t pmm_get_allocated_pages(void);
uint64_t pmm_get_total_bytes(void);
uint32_t pmm_get_frame_count(void);

#endif
