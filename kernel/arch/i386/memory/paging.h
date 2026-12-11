#ifndef SOLACE_I386_PAGING_H
#define SOLACE_I386_PAGING_H

#include "types.h"

void paging_load_and_enable(uint32_t page_directory_physical);
void paging_invalidate_page(uint32_t virtual_address);
uint32_t paging_read_cr0(void);
uint32_t paging_read_cr3(void);
int paging_is_enabled(void);

#endif
