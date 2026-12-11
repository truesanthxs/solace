#include "vga.h"
#include "idt.h"
#include "pic.h"
#include "pit.h"
#include "keyboard.h"
#include "serial.h"
#include "isr.h"
#include "boot_info.h"
#include "pmm.h"
#include "vmm.h"
#include "heap.h"
#include "paging.h"
#include "memory_test.h"

static int serial_ready;
static size_t input_column;
static size_t input_row;
static size_t timer_row;
static size_t modifier_row;
static void console_write(const char *text);

static void console_write_u32(uint32_t value)
{
    char digits[10];
    uint32_t count = 0;
    if (value == 0u) {
        console_write("0");
        return;
    }
    while (value != 0u && count < sizeof(digits)) {
        digits[count++] = (char)('0' + (value % 10u));
        value /= 10u;
    }
    while (count != 0u) {
        char one[2] = {digits[--count], '\0'};
        console_write(one);
    }
}

static void console_write_hex32(uint32_t value)
{
    static const char digits[] = "0123456789ABCDEF";
    int shift;
    vga_write_hex(value);
    if (!serial_ready) return;
    (void)serial_write_string("0x");
    for (shift = 28; shift >= 0; shift -= 4) {
        if (serial_write_char(digits[(value >> shift) & 0x0Fu]) != 0) return;
    }
}

static void console_write(const char *text)
{
    vga_write_string(text);
    if (serial_ready) {
        (void)serial_write_string(text);
    }
}

static void write_status(const char *name, int ready)
{
    vga_set_attribute(ready ? VGA_COLOR_LIGHT_GREEN : VGA_COLOR_LIGHT_RED);
    console_write(ready ? "[OK] " : "[FAIL] ");
    vga_set_attribute(VGA_COLOR_WHITE);
    console_write(name);
    console_write("\n");
}

static void show_modifiers(uint8_t state)
{
    vga_set_cursor(0u, modifier_row);
    vga_write_string("Modifiers: Shift ");
    vga_write_string((state & KEYBOARD_MOD_SHIFT) ? "on " : "off");
    vga_write_string(" Caps ");
    vga_write_string((state & KEYBOARD_MOD_CAPS) ? "on " : "off");
    vga_write_string(" Ctrl ");
    vga_write_string((state & KEYBOARD_MOD_CTRL) ? "on " : "off");
    vga_write_string(" Alt ");
    vga_write_string((state & KEYBOARD_MOD_ALT) ? "on " : "off");
    vga_set_cursor(input_column, input_row);
}

static void halt_forever(void)
{
    __asm__ volatile ("cli");
    for (;;) {
        __asm__ volatile ("hlt");
    }
}

void kernel_main(const struct boot_info *boot_info)
{
    uint64_t displayed_ticks = ~(uint64_t)0;
    uint8_t displayed_modifiers = 0xFFu;
    int keyboard_ready;
    uint32_t usable_pages;

    __asm__ volatile ("cli");
    vga_initialize();
#ifdef SOLACE_VGA_TEST
    {
        int result = vga_self_test();
        vga_initialize();
        if (result == 0) {
            vga_write_string("VGA driver self-test: PASS\n");
        } else {
            vga_set_attribute(VGA_COLOR_LIGHT_RED);
            vga_write_string("VGA driver self-test: FAIL ");
            vga_write_hex((uint32_t)result);
            vga_put_char('\n');
        }
    }
    for (;;) __asm__ volatile ("hlt");
#endif
#ifdef SOLACE_KEYBOARD_TEST
    {
        int result = keyboard_init() == 0 ? keyboard_self_test() : 8;
        vga_initialize();
        if (result == 0) {
            vga_write_string("PS/2 keyboard queue self-test: PASS\n");
        } else {
            vga_set_attribute(VGA_COLOR_LIGHT_RED);
            vga_write_string("PS/2 keyboard queue self-test: FAIL ");
            vga_write_hex((uint32_t)result);
            vga_put_char('\n');
        }
    }
    for (;;) __asm__ volatile ("hlt");
#endif
    serial_ready = serial_init() == 0;

    vga_set_attribute(VGA_COLOR_LIGHT_CYAN);
    console_write("SOLACE\n");
    vga_set_attribute(VGA_COLOR_WHITE);
    console_write("Minimal Operating System\n\n");
    console_write("Version: 0.7.0\n");
    console_write("Architecture: i386\n\nDrivers:\n");
    write_status("VGA text mode", 1);
    if (serial_ready) {
        write_status("Serial COM1 115200 8N1", 1);
    } else {
        write_status("Serial COM1 unavailable", 0);
    }

    /* Entry arrives with IF clear. Keep it clear until all routing is ready. */
    idt_initialize();
    pic_initialize();
    console_write("Interrupt infrastructure initialized.\n");
    if (pit_initialize(PIT_DEFAULT_FREQUENCY) != 0) {
        vga_set_attribute(0x0Cu);
        console_write("Error: PIT frequency configuration failed.\nSystem halted.\n");
        halt_forever();
    }
    write_status("PIT 100 Hz", 1);

    keyboard_ready = keyboard_init() == 0;
    if (keyboard_ready) {
        if (pic_set_mask(1u, 0) != 0) keyboard_ready = 0;
    }
    if (keyboard_ready) {
        write_status("PS/2 keyboard IRQ1", 1);
    } else {
        (void)pic_set_mask(1u, 1);
        write_status("PS/2 keyboard unavailable; IRQ1 masked", 0);
    }
    if (pic_set_mask(0u, 0) != 0) {
        vga_set_attribute(0x0Cu);
        console_write("Error: unable to unmask timer IRQ.\nSystem halted.\n");
        halt_forever();
    }

    if (boot_info != (const struct boot_info *)BOOT_INFO_ADDRESS ||
        boot_info->magic != BOOT_INFO_MAGIC || boot_info->version != BOOT_INFO_VERSION ||
        (boot_info->flags & BOOT_INFO_E820_VALID) == 0u ||
        (boot_info->flags & BOOT_INFO_E820_TRUNCATED) != 0u ||
        boot_info->e820_count == 0u || boot_info->e820_count > BOOT_INFO_MAX_E820) {
        vga_set_attribute(VGA_COLOR_LIGHT_RED);
        console_write("Error: BIOS E820 memory map is unavailable or invalid.\n");
        console_write("Memory initialization stopped safely.\n");
        halt_forever();
    }
    if (pmm_init(boot_info) != 0) {
        vga_set_attribute(VGA_COLOR_LIGHT_RED);
        console_write("Error: physical memory manager initialization failed.\n");
        halt_forever();
    }
    if (vmm_init() != 0) {
        vga_set_attribute(VGA_COLOR_LIGHT_RED);
        console_write("Error: initial page tables could not be built.\n");
        halt_forever();
    }
    if (vmm_enable_paging() != 0 || !paging_is_enabled()) {
        vga_set_attribute(VGA_COLOR_LIGHT_RED);
        console_write("Error: paging activation failed.\n");
        halt_forever();
    }
    if (heap_init(KERNEL_HEAP_BASE, KERNEL_HEAP_LIMIT) != 0) {
        vga_set_attribute(VGA_COLOR_LIGHT_RED);
        console_write("Error: kernel heap initialization failed.\n");
        halt_forever();
    }

    usable_pages = pmm_get_total_pages();
    console_write("Memory map entries: ");
    console_write_u32(boot_info->e820_count);
    console_write("\nUsable RAM: ");
    console_write_u32(usable_pages / 256u);
    console_write(" MiB (pages: ");
    console_write_u32(usable_pages);
    console_write(")\nFree pages: ");
    console_write_u32(pmm_get_free_pages());
    console_write("  Allocated pages: ");
    console_write_u32(pmm_get_allocated_pages());
    console_write("\nPage size: 4096 bytes  Paging: enabled\nCR3: ");
    console_write_hex32(paging_read_cr3());
    console_write("\nHeap: ");
    console_write_hex32(heap_get_start());
    console_write("  Size: ");
    console_write_u32(heap_get_size());
    console_write(" bytes\n");

#ifdef SOLACE_MEMORY_TEST
    {
        int result = memory_self_test();
        if (result == 0) {
            write_status("PMM, paging/VMM, and heap tests", 1);
        } else {
            vga_set_attribute(VGA_COLOR_LIGHT_RED);
            console_write("Memory self-test failed: ");
            console_write_u32((uint32_t)result);
            console_write("\n");
            halt_forever();
        }
    }
#endif

    console_write("\nKeyboard test: type below.\nInput: ");
    vga_get_cursor(&input_column, &input_row);
    timer_row = input_row + 1u;
    modifier_row = timer_row + 1u;
    vga_set_cursor(0u, timer_row);
    vga_write_string("Timer ticks: 0x00000000");
    show_modifiers(0u);
    vga_set_cursor(input_column, input_row);

    __asm__ volatile ("sti" : : : "memory");

#if defined(SOLACE_TEST_EXCEPTION_UD2)
    isr_test_no_error_code();
#elif defined(SOLACE_TEST_EXCEPTION_GP)
    isr_test_error_code();
#endif

    for (;;) {
        int character;
        uint64_t ticks = pit_get_ticks();

        keyboard_poll();
        while ((character = keyboard_getchar()) >= 0) {
            if (character == '\b') {
                vga_set_cursor(input_column, input_row);
                vga_put_char('\b');
                vga_get_cursor(&input_column, &input_row);
                if (serial_ready) (void)serial_write_string("\b \b");
            } else if (character >= 1 && character <= 26) {
                vga_set_cursor(input_column, input_row);
                vga_put_char('^');
                vga_put_char((char)('A' + character - 1));
                vga_get_cursor(&input_column, &input_row);
                if (serial_ready) (void)serial_write_char((char)character);
            } else {
                vga_set_cursor(input_column, input_row);
                vga_put_char((char)character);
                vga_get_cursor(&input_column, &input_row);
                if (serial_ready) {
                    if (character == '\n') (void)serial_write_string("\r\n");
                    else (void)serial_write_char((char)character);
                }
            }
        }

        if (ticks != displayed_ticks) {
            vga_set_cursor(13u, timer_row);
            vga_write_hex((uint32_t)ticks);
            vga_write_string("      ");
            vga_set_cursor(input_column, input_row);
            displayed_ticks = ticks;
        }
        if (keyboard_get_modifiers() != displayed_modifiers) {
            displayed_modifiers = keyboard_get_modifiers();
            show_modifiers(displayed_modifiers);
        }
        __asm__ volatile ("hlt");
    }
}
