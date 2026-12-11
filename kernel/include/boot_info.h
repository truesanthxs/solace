#ifndef SOLACE_BOOT_INFO_H
#define SOLACE_BOOT_INFO_H

#include "types.h"

#define BOOT_INFO_ADDRESS 0x5000u
#define BOOT_INFO_MAGIC 0x424C4F53u /* "SOLB" */
#define BOOT_INFO_VERSION 1u
#define BOOT_INFO_E820_VALID 0x00000001u
#define BOOT_INFO_E820_TRUNCATED 0x00000002u
#define BOOT_INFO_MAX_E820 32u
#define E820_TYPE_USABLE 1u

struct e820_entry {
    uint64_t base;
    uint64_t length;
    uint32_t type;
    uint32_t attributes;
};

struct boot_info {
    uint32_t magic;
    uint32_t version;
    uint32_t e820_count;
    uint32_t flags;
    struct e820_entry e820[BOOT_INFO_MAX_E820];
};

_Static_assert(sizeof(struct e820_entry) == 24u, "E820 record layout must match Stage 2");
_Static_assert(sizeof(struct boot_info) == 784u, "boot-info layout must match Stage 2");

#endif
