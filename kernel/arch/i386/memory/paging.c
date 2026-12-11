#include "paging.h"

int paging_is_enabled(void)
{
    return (paging_read_cr0() & 0x80000000u) != 0u;
}
