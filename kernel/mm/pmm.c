#include "pmm.h"

#define BITMAP_BYTES (PMM_MAX_FRAMES / 8u)
#define PHYSICAL_LIMIT 0x100000000ull

/* Usable bitmap is formed from E820, with reserved entries taking priority. */
static uint8_t usable_bitmap[BITMAP_BYTES];
static uint8_t used_bitmap[BITMAP_BYTES];
static uint8_t allocated_bitmap[BITMAP_BYTES];
static uint32_t frame_count;
static uint32_t total_pages;
static uint32_t free_pages;
static uint32_t allocated_pages;
static uint32_t allocation_hint;

static int bitmap_test(const uint8_t *bitmap, uint32_t frame)
{
    return (bitmap[frame >> 3] & (uint8_t)(1u << (frame & 7u))) != 0u;
}

static void bitmap_set(uint8_t *bitmap, uint32_t frame)
{
    bitmap[frame >> 3] |= (uint8_t)(1u << (frame & 7u));
}

static void bitmap_clear(uint8_t *bitmap, uint32_t frame)
{
    bitmap[frame >> 3] &= (uint8_t)~(1u << (frame & 7u));
}

static uint64_t clipped_end(uint64_t base, uint64_t length)
{
    if (length > PHYSICAL_LIMIT - base) return PHYSICAL_LIMIT;
    return base + length;
}

static void mark_range(uint8_t *bitmap, uint64_t base, uint64_t end, int set)
{
    uint64_t first;
    uint64_t last;
    uint64_t frame;

    if (base >= PHYSICAL_LIMIT || end <= base) return;
    if (end > PHYSICAL_LIMIT) end = PHYSICAL_LIMIT;
    /* Only fully covered pages are allocatable; any overlap reserves a page. */
    first = set ? ((base + PAGE_SIZE - 1u) >> 12) : (base >> 12);
    last = set ? (end >> 12) : ((end + PAGE_SIZE - 1u) >> 12);
    if (last > PMM_MAX_FRAMES) last = PMM_MAX_FRAMES;
    for (frame = first; frame < last; ++frame) {
        if (set) bitmap_set(bitmap, (uint32_t)frame);
        else bitmap_clear(bitmap, (uint32_t)frame);
    }
}

int pmm_init(const struct boot_info *boot_info)
{
    uint32_t index;
    uint32_t highest_frame = 0;

    if (boot_info == 0 || boot_info->magic != BOOT_INFO_MAGIC ||
        boot_info->version != BOOT_INFO_VERSION ||
        (boot_info->flags & BOOT_INFO_E820_VALID) == 0u ||
        (boot_info->flags & BOOT_INFO_E820_TRUNCATED) != 0u ||
        boot_info->e820_count == 0u || boot_info->e820_count > BOOT_INFO_MAX_E820) {
        return -1;
    }

    for (index = 0; index < BITMAP_BYTES; ++index) {
        usable_bitmap[index] = 0u;
        used_bitmap[index] = 0xFFu;
        allocated_bitmap[index] = 0u;
    }
    total_pages = free_pages = allocated_pages = allocation_hint = 0;
    frame_count = 0;

    /* First collect usable, enabled E820 pages, clipping above 4 GiB. */
    for (index = 0; index < boot_info->e820_count; ++index) {
        const struct e820_entry *entry = &boot_info->e820[index];
        uint64_t end;
        if (entry->length == 0u || entry->base >= PHYSICAL_LIMIT ||
            (entry->attributes & 1u) == 0u || entry->type != E820_TYPE_USABLE) {
            continue;
        }
        end = clipped_end(entry->base, entry->length);
        mark_range(usable_bitmap, entry->base, end, 1);
        if ((end >> 12) > highest_frame) highest_frame = (uint32_t)(end >> 12);
    }

    /* Non-usable or disabled descriptors override any overlapping usable map. */
    for (index = 0; index < boot_info->e820_count; ++index) {
        const struct e820_entry *entry = &boot_info->e820[index];
        uint64_t end;
        if (entry->length == 0u || entry->base >= PHYSICAL_LIMIT) {
            continue;
        }
        if (entry->type == E820_TYPE_USABLE && (entry->attributes & 1u) != 0u) {
            continue;
        }
        end = clipped_end(entry->base, entry->length);
        mark_range(usable_bitmap, entry->base, end, 0);
    }

    if (highest_frame > PMM_MAX_FRAMES) highest_frame = PMM_MAX_FRAMES;
    frame_count = highest_frame;
    for (index = 0; index < frame_count; ++index) {
        if (bitmap_test(usable_bitmap, index)) {
            bitmap_clear(used_bitmap, index);
            ++total_pages;
            ++free_pages;
        }
    }
    if (total_pages == 0u) return -1;

    /* Reserve firmware/low memory, boot payloads, kernel/BSS, and live stack. */
    if (pmm_reserve_range(0u, 0x00100000u) != 0 ||
        pmm_reserve_range(0x00008000u, 0x00000400u) != 0 ||
        pmm_reserve_range(BOOT_INFO_ADDRESS, sizeof(*boot_info)) != 0) {
        return -1;
    }
    extern uint8_t __kernel_start;
    extern uint8_t __kernel_end;
    if (pmm_reserve_range((uint32_t)&__kernel_start,
                          (uint32_t)&__kernel_end - (uint32_t)&__kernel_start) != 0 ||
        pmm_reserve_range(0x00080000u, 0x00010000u) != 0) {
        return -1;
    }
    allocation_hint = 0x00100000u / PAGE_SIZE;
    return 0;
}

int pmm_reserve_range(uint32_t start, uint32_t length)
{
    uint64_t end = (uint64_t)start + length;
    uint32_t first;
    uint32_t last;
    uint32_t frame;

    if (end > PHYSICAL_LIMIT) end = PHYSICAL_LIMIT;
    if (length == 0u) return 0;
    first = start / PAGE_SIZE;
    last = (uint32_t)((end + PAGE_SIZE - 1u) / PAGE_SIZE);
    if (last > frame_count) last = frame_count;
    for (frame = first; frame < last; ++frame) {
        if (bitmap_test(usable_bitmap, frame) && !bitmap_test(used_bitmap, frame)) {
            bitmap_set(used_bitmap, frame);
            --free_pages;
        }
    }
    return 0;
}

uint32_t pmm_alloc_page_below(uint32_t exclusive_limit)
{
    uint32_t limit_frame = (uint32_t)(((uint64_t)exclusive_limit + PAGE_SIZE - 1u) >> 12);
    uint32_t frame;
    uint32_t start;

    if (limit_frame > frame_count) limit_frame = frame_count;
    if (limit_frame == 0u || free_pages == 0u) return 0u;
    start = allocation_hint < limit_frame ? allocation_hint : 0u;
    for (frame = start; frame < limit_frame; ++frame) {
        if (!bitmap_test(used_bitmap, frame)) goto found;
    }
    for (frame = 0; frame < start; ++frame) {
        if (!bitmap_test(used_bitmap, frame)) goto found;
    }
    return 0u;

found:
    bitmap_set(used_bitmap, frame);
    bitmap_set(allocated_bitmap, frame);
    --free_pages;
    ++allocated_pages;
    allocation_hint = frame + 1u;
    if (allocation_hint >= frame_count) allocation_hint = 0u;
    return frame * PAGE_SIZE;
}

uint32_t pmm_alloc_page(void)
{
    return pmm_alloc_page_below(0xFFFFFFFFu);
}

int pmm_free_page(uint32_t physical_address)
{
    uint32_t frame;
    if ((physical_address & (PAGE_SIZE - 1u)) != 0u) return -1;
    frame = physical_address / PAGE_SIZE;
    if (frame >= frame_count || !bitmap_test(allocated_bitmap, frame)) return -1;
    bitmap_clear(allocated_bitmap, frame);
    bitmap_clear(used_bitmap, frame);
    ++free_pages;
    --allocated_pages;
    if (frame < allocation_hint) allocation_hint = frame;
    return 0;
}

uint32_t pmm_get_total_pages(void) { return total_pages; }
uint32_t pmm_get_free_pages(void) { return free_pages; }
uint32_t pmm_get_allocated_pages(void) { return allocated_pages; }
uint64_t pmm_get_total_bytes(void) { return (uint64_t)total_pages * PAGE_SIZE; }
uint32_t pmm_get_frame_count(void) { return frame_count; }
