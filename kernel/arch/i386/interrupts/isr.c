#include "isr.h"
#include "idt.h"
#include "pic.h"
#include "vga.h"

static const char *const exception_names[32] = {
    "Divide Error", "Debug", "Non-Maskable Interrupt", "Breakpoint",
    "Overflow", "Bound Range Exceeded", "Invalid Opcode", "Device Not Available",
    "Double Fault", "Coprocessor Segment Overrun", "Invalid TSS",
    "Segment Not Present", "Stack-Segment Fault", "General Protection Fault",
    "Page Fault", "Reserved", "x87 Floating-Point Exception", "Alignment Check",
    "Machine Check", "SIMD Floating-Point Exception", "Virtualization Exception",
    "Control Protection Exception", "Reserved", "Reserved", "Reserved",
    "Reserved", "Reserved", "Reserved", "Hypervisor Injection Exception",
    "VMM Communication Exception", "Security Exception", "Reserved"
};

static irq_handler_t irq_handlers[16];

static void halt_forever(void)
{
    __asm__ volatile ("cli");
    for (;;) {
        __asm__ volatile ("hlt");
    }
}

int irq_register_handler(uint8_t irq, irq_handler_t handler)
{
    if (irq >= 16u || handler == 0) {
        return -1;
    }
    irq_handlers[irq] = handler;
    return 0;
}

void interrupt_dispatch(struct interrupt_frame *frame)
{
    uint32_t vector = frame->vector;

    if (vector < 32u) {
        vga_set_attribute(0x0Cu);
        vga_write_string("\nFATAL CPU EXCEPTION: ");
        vga_write_string(exception_names[vector]);
        vga_write_string("\nVector: ");
        vga_write_hex(vector);
        vga_write_string("  Error code: ");
        vga_write_hex(frame->error_code);
        vga_write_string("\nEIP: ");
        vga_write_hex(frame->eip);
        vga_write_string("\nSystem halted.\n");
        halt_forever();
    }

    if (vector < 48u) {
        uint8_t irq = (uint8_t)(vector - 32u);
        if (irq_handlers[irq] != 0) {
            irq_handlers[irq]();
        }
        pic_send_eoi(irq);
        return;
    }

    vga_set_attribute(0x0Cu);
    vga_write_string("\nFATAL UNHANDLED INTERRUPT: vector ");
    vga_write_hex(vector);
    vga_write_string("\nSystem halted.\n");
    halt_forever();
}

void isr_test_no_error_code(void)
{
    __asm__ volatile ("ud2");
}

void isr_test_error_code(void)
{
    /* Selector 0x18 is beyond the three-entry GDT and raises #GP with an error. */
    __asm__ volatile ("movw $0x18, %%ax; movw %%ax, %%ds" ::: "eax", "memory");
}
