#include "vga.h"
#include "idt.h"
#include "pic.h"
#include "pit.h"

static void halt_forever(void)
{
    __asm__ volatile ("cli");
    for (;;) {
        __asm__ volatile ("hlt");
    }
}

void kernel_main(void)
{
    uint64_t displayed_ticks = ~(uint64_t)0;

    __asm__ volatile ("cli");
    vga_initialize();

    vga_set_attribute(0x0Bu);
    vga_write_string("SOLACE\n");
    vga_set_attribute(0x0Fu);
    vga_write_string("Minimal Operating System\n\n");
    vga_write_string("Version: 0.5.0\n");
    vga_write_string("Architecture: i386\n");
    vga_write_string("Boot Mode: BIOS\n");
    vga_write_string("CPU Mode: Protected Mode\n");
    vga_write_string("Kernel Language: C\n\n");
    vga_write_string("Installing IDT, PIC, and PIT...\n");

    /* Entry arrives with IF clear. Keep it clear until all routing is ready. */
    idt_initialize();
    pic_initialize();
    if (pit_initialize(PIT_DEFAULT_FREQUENCY) != 0) {
        vga_set_attribute(0x0Cu);
        vga_write_string("Error: PIT frequency configuration failed.\n");
        vga_write_string("System halted.\n");
        halt_forever();
    }
    if (pic_set_mask(0u, 0) != 0) {
        vga_set_attribute(0x0Cu);
        vga_write_string("Error: unable to unmask timer IRQ.\n");
        vga_write_string("System halted.\n");
        halt_forever();
    }

    vga_set_attribute(0x0Au);
    vga_write_string("Interrupt subsystem ready. Timer: 100 Hz.\n");
    vga_write_string("Master PIC mask: ");
    vga_write_hex(pic_master_mask());
    vga_write_string("  Slave PIC mask: ");
    vga_write_hex(pic_slave_mask());
    vga_write_string("\nTimer ticks: 0x00000000\n");

    __asm__ volatile ("sti" : : : "memory");

#if defined(SOLACE_TEST_EXCEPTION_UD2)
    extern void isr_test_no_error_code(void);
    isr_test_no_error_code();
#elif defined(SOLACE_TEST_EXCEPTION_GP)
    extern void isr_test_error_code(void);
    isr_test_error_code();
#endif

    for (;;) {
        uint64_t ticks = pit_get_ticks();
        if (ticks != displayed_ticks) {
            vga_set_cursor(13u, 12u);
            vga_write_hex((uint32_t)ticks);
            vga_write_string("      ");
            displayed_ticks = ticks;
        }
        __asm__ volatile ("hlt");
    }
}
