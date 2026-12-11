#include "commands.h"
#include "shell.h"
#include "version.h"
#include "vga.h"
#include "pmm.h"
#include "heap.h"
#include "pit.h"
#include "io.h"
#include "vmm.h"

typedef void (*shell_command_handler)(void);

struct shell_command {
    const char *name;
    const char *description;
    shell_command_handler handler;
};

static void command_help(void);
static void command_clear(void);
static void command_about(void);
static void command_version(void);
static void command_cpuinfo(void);
static void command_meminfo(void);
static void command_uptime(void);
static void command_reboot(void);

static const struct shell_command commands[] = {
    {"help", "List available commands", command_help},
    {"clear", "Clear the terminal", command_clear},
    {"about", "Display Solace project information", command_about},
    {"version", "Display the kernel version", command_version},
    {"cpuinfo", "Display basic processor information", command_cpuinfo},
    {"meminfo", "Display physical and virtual memory information", command_meminfo},
    {"uptime", "Display elapsed system time", command_uptime},
    {"reboot", "Request a system reset", command_reboot}
};

static int string_equal(const char *left, const char *right)
{
    while (*left != '\0' && *left == *right) {
        ++left;
        ++right;
    }
    return *left == '\0' && *right == '\0';
}

size_t shell_command_count(void)
{
    return sizeof(commands) / sizeof(commands[0]);
}

int shell_command_is_registered(const char *name)
{
    size_t index;
    if (name == 0) return 0;
    for (index = 0u; index < shell_command_count(); ++index) {
        if (string_equal(name, commands[index].name)) return 1;
    }
    return 0;
}

int shell_execute_command(size_t argument_count, char *arguments[])
{
    size_t index;

    if (argument_count == 0u) return 0;
    if (arguments == 0 || arguments[0] == 0) return -1;
    for (index = 0u; index < shell_command_count(); ++index) {
        if (string_equal(arguments[0], commands[index].name)) {
            if (argument_count != 1u) {
                shell_write("Usage: ");
                shell_write(commands[index].name);
                shell_write(" (this command takes no arguments)\n");
                return 0;
            }
            commands[index].handler();
            return 0;
        }
    }
    shell_write("Unknown command: ");
    shell_write(arguments[0]);
    shell_write(". Type 'help' to list commands.\n");
    return 0;
}

static void command_help(void)
{
    size_t index;
    shell_write("Available commands:\n");
    for (index = 0u; index < shell_command_count(); ++index) {
        shell_write("  ");
        shell_write(commands[index].name);
        shell_write(" - ");
        shell_write(commands[index].description);
        shell_write("\n");
    }
}

static void command_clear(void)
{
    vga_set_attribute(VGA_COLOR_WHITE);
    vga_clear();
}

static void command_about(void)
{
    shell_write("Solace is an experimental operating system built from scratch.\n");
    shell_write("Architecture: 32-bit x86. Kernel: C with x86 Assembly.\n");
    shell_write("This milestone adds a small command shell to the kernel.\n");
}

static void command_version(void)
{
    shell_write("Solace v" SOLACE_VERSION "\n");
}

static int cpuid_available(void)
{
    uint32_t original_flags;
    uint32_t changed_flags;
    uint32_t observed_flags;

    __asm__ volatile ("pushfl; popl %0" : "=r"(original_flags));
    changed_flags = original_flags ^ (1u << 21);
    __asm__ volatile ("pushl %0; popfl" : : "r"(changed_flags) : "cc", "memory");
    __asm__ volatile ("pushfl; popl %0" : "=r"(observed_flags));
    __asm__ volatile ("pushl %0; popfl" : : "r"(original_flags) : "cc", "memory");
    return ((observed_flags ^ original_flags) & (1u << 21)) != 0u;
}

static void cpuid(uint32_t leaf, uint32_t *eax, uint32_t *ebx, uint32_t *ecx, uint32_t *edx)
{
    uint32_t out_a;
    uint32_t out_b;
    uint32_t out_c;
    uint32_t out_d;
    __asm__ volatile ("cpuid" : "=a"(out_a), "=b"(out_b), "=c"(out_c), "=d"(out_d)
                      : "a"(leaf), "c"(0u) : "memory");
    if (eax != 0) *eax = out_a;
    if (ebx != 0) *ebx = out_b;
    if (ecx != 0) *ecx = out_c;
    if (edx != 0) *edx = out_d;
}

static void command_cpuinfo(void)
{
    uint32_t maximum_leaf;
    uint32_t vendor_ebx;
    uint32_t vendor_ecx;
    uint32_t vendor_edx;
    uint32_t leaf1_eax;
    uint32_t features_edx;
    char vendor[13];
    uint32_t family;
    uint32_t model;
    uint32_t base_family;
    uint32_t base_model;

    if (!cpuid_available()) {
        shell_write("CPUID is not supported by this processor.\n");
        return;
    }
    cpuid(0u, &maximum_leaf, &vendor_ebx, &vendor_ecx, &vendor_edx);
    vendor[0] = (char)(vendor_ebx & 0xFFu);
    vendor[1] = (char)((vendor_ebx >> 8) & 0xFFu);
    vendor[2] = (char)((vendor_ebx >> 16) & 0xFFu);
    vendor[3] = (char)((vendor_ebx >> 24) & 0xFFu);
    vendor[4] = (char)(vendor_edx & 0xFFu);
    vendor[5] = (char)((vendor_edx >> 8) & 0xFFu);
    vendor[6] = (char)((vendor_edx >> 16) & 0xFFu);
    vendor[7] = (char)((vendor_edx >> 24) & 0xFFu);
    vendor[8] = (char)(vendor_ecx & 0xFFu);
    vendor[9] = (char)((vendor_ecx >> 8) & 0xFFu);
    vendor[10] = (char)((vendor_ecx >> 16) & 0xFFu);
    vendor[11] = (char)((vendor_ecx >> 24) & 0xFFu);
    vendor[12] = '\0';

    shell_write("Vendor: ");
    shell_write(vendor);
    shell_write("\nMaximum basic CPUID leaf: ");
    shell_write_u32(maximum_leaf);
    shell_write("\n");
    if (maximum_leaf < 1u) {
        shell_write("Version and feature information is unavailable.\n");
        return;
    }

    cpuid(1u, &leaf1_eax, 0, 0, &features_edx);
    base_family = (leaf1_eax >> 8) & 0x0Fu;
    base_model = (leaf1_eax >> 4) & 0x0Fu;
    family = base_family == 0x0Fu ? base_family + ((leaf1_eax >> 20) & 0xFFu) : base_family;
    model = (base_family == 0x06u || base_family == 0x0Fu)
        ? (((leaf1_eax >> 16) & 0x0Fu) << 4) | base_model : base_model;
    shell_write("Family: ");
    shell_write_u32(family);
    shell_write("  Model: ");
    shell_write_u32(model);
    shell_write("  Stepping: ");
    shell_write_u32(leaf1_eax & 0x0Fu);
    shell_write("\nFeature flags (EDX): ");
    shell_write_hex32(features_edx);
    shell_write("\n");
}

static void command_meminfo(void)
{
    uint32_t total_pages = pmm_get_total_pages();
    uint32_t free_pages = pmm_get_free_pages();
    uint32_t used_pages = total_pages >= free_pages ? total_pages - free_pages : 0u;
    uint32_t heap_size = heap_get_size();
    uint32_t heap_capacity = KERNEL_HEAP_LIMIT - heap_get_start();

    shell_write("Usable physical memory: ");
    shell_write_u32(total_pages / 256u);
    shell_write(" MiB (pages: ");
    shell_write_u32(total_pages);
    shell_write(")\nFree physical pages: ");
    shell_write_u32(free_pages);
    shell_write(" (");
    shell_write_u32(free_pages / 256u);
    shell_write(" MiB)\nUsed usable pages: ");
    shell_write_u32(used_pages);
    shell_write(" (includes reserved usable ranges)\nPMM allocated pages: ");
    shell_write_u32(pmm_get_allocated_pages());
    shell_write("\nPage size: ");
    shell_write_u32(PAGE_SIZE);
    shell_write(" bytes\nHeap base: ");
    shell_write_hex32(heap_get_start());
    shell_write("\nHeap mapped: ");
    shell_write_u32(heap_size);
    shell_write(" bytes; available virtual capacity: ");
    shell_write_u32(heap_capacity >= heap_size ? heap_capacity - heap_size : 0u);
    shell_write(" bytes\nPage directory: ");
    shell_write_hex32(vmm_get_page_directory());
    shell_write("\n");
}

static uint32_t divide_u64_u32(uint64_t value, uint32_t divisor, uint64_t *quotient)
{
    uint64_t result = 0u;
    uint64_t remainder = 0u;
    int bit;

    if (divisor == 0u) {
        if (quotient != 0) *quotient = 0u;
        return 0u;
    }
    for (bit = 63; bit >= 0; --bit) {
        remainder = (remainder << 1) | ((value >> bit) & 1u);
        if (remainder >= divisor) {
            remainder -= divisor;
            result |= (uint64_t)1u << bit;
        }
    }
    if (quotient != 0) *quotient = result;
    return (uint32_t)remainder;
}

static void command_uptime(void)
{
    uint32_t frequency = pit_get_frequency();
    uint64_t total_seconds;
    uint64_t total_minutes;
    uint64_t hours;
    uint32_t seconds;
    uint32_t minutes;

    if (frequency == 0u) {
        shell_write("PIT timer is not available.\n");
        return;
    }
    (void)divide_u64_u32(pit_get_ticks(), frequency, &total_seconds);
    seconds = divide_u64_u32(total_seconds, 60u, &total_minutes);
    minutes = divide_u64_u32(total_minutes, 60u, &hours);
    shell_write("Uptime: ");
    shell_write_u64(hours);
    shell_write(":");
    if (minutes < 10u) shell_write("0");
    shell_write_u32(minutes);
    shell_write(":");
    if (seconds < 10u) shell_write("0");
    shell_write_u32(seconds);
    shell_write(" (ticks: ");
    shell_write_u64(pit_get_ticks());
    shell_write(")\n");
}

static void command_reboot(void)
{
    uint32_t attempts;

    /* The legacy 8042 controller reset command is supported by standard PC BIOSes. */
    for (attempts = 0u; attempts < 100000u; ++attempts) {
        uint8_t status = inb(0x64u);
        if (status == 0xFFu) {
            shell_write("Reboot unavailable: keyboard controller did not respond.\n");
            return;
        }
        if ((status & 0x02u) == 0u) break;
    }
    if (attempts == 100000u) {
        shell_write("Reboot unavailable: keyboard controller is busy.\n");
        return;
    }

    shell_write("Requesting reboot through the 8042 controller...\n");
    outb(0x64u, 0xFEu);
    io_wait();
    for (attempts = 0u; attempts < 10000000u; ++attempts) {
        __asm__ volatile ("pause");
    }
    shell_write("The controller did not reset the system; the kernel remains active.\n");
}
