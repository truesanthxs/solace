#include "vga.h"

void kernel_main(void)
{
    vga_initialize();

    vga_set_attribute(0x0Bu);
    vga_write_string("SOLACE\n");
    vga_set_attribute(0x0Fu);
    vga_write_string("Minimal Operating System\n\n");
    vga_write_string("Version: 0.4.0\n");
    vga_write_string("Architecture: i386\n");
    vga_write_string("Boot Mode: BIOS\n");
    vga_write_string("CPU Mode: Protected Mode\n");
    vga_write_string("Kernel Language: C\n\n");
    vga_set_attribute(0x0Au);
    vga_write_string("Kernel initialization successful.\n");

    for (;;) {
        __asm__ volatile ("cli; hlt");
    }
}
