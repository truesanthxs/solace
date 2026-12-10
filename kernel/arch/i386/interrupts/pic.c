#include "pic.h"

#define PIC_MASTER_COMMAND 0x20u
#define PIC_MASTER_DATA    0x21u
#define PIC_SLAVE_COMMAND  0xA0u
#define PIC_SLAVE_DATA     0xA1u
#define PIC_EOI            0x20u

static uint8_t master_mask_value = 0xFFu;
static uint8_t slave_mask_value = 0xFFu;

static void outb(uint16_t port, uint8_t value)
{
    __asm__ volatile ("outb %0, %1" : : "a"(value), "Nd"(port));
}

static void io_wait(void)
{
    outb(0x80u, 0u);
}

void pic_initialize(void)
{
    /* ICW1 starts initialization; ICW2 offsets, ICW3 cascade, ICW4 8086 mode. */
    outb(PIC_MASTER_COMMAND, 0x11u); io_wait();
    outb(PIC_SLAVE_COMMAND, 0x11u); io_wait();
    outb(PIC_MASTER_DATA, 32u); io_wait();
    outb(PIC_SLAVE_DATA, 40u); io_wait();
    outb(PIC_MASTER_DATA, 0x04u); io_wait();
    outb(PIC_SLAVE_DATA, 0x02u); io_wait();
    outb(PIC_MASTER_DATA, 0x01u); io_wait();
    outb(PIC_SLAVE_DATA, 0x01u); io_wait();

    /* All IRQs start masked; cascade is enabled only if a slave IRQ is unmasked. */
    master_mask_value = 0xFFu;
    slave_mask_value = 0xFFu;
    outb(PIC_MASTER_DATA, master_mask_value);
    outb(PIC_SLAVE_DATA, slave_mask_value);
}

int pic_set_mask(uint8_t irq, int masked)
{
    uint8_t bit;

    if (irq >= 16u) {
        return -1;
    }
    if (irq < 8u) {
        bit = (uint8_t)(1u << irq);
        if (masked) master_mask_value |= bit;
        else master_mask_value &= (uint8_t)~bit;
        /* Keep cascade available whenever any slave line is enabled. */
        if (slave_mask_value == 0xFFu) master_mask_value |= 0x04u;
        else master_mask_value &= (uint8_t)~0x04u;
        outb(PIC_MASTER_DATA, master_mask_value);
    } else {
        bit = (uint8_t)(1u << (irq - 8u));
        if (masked) slave_mask_value |= bit;
        else slave_mask_value &= (uint8_t)~bit;
        if (slave_mask_value == 0xFFu) master_mask_value |= 0x04u;
        else master_mask_value &= (uint8_t)~0x04u;
        outb(PIC_SLAVE_DATA, slave_mask_value);
        outb(PIC_MASTER_DATA, master_mask_value);
    }
    return 0;
}

void pic_send_eoi(uint8_t irq)
{
    if (irq >= 8u && irq < 16u) {
        outb(PIC_SLAVE_COMMAND, PIC_EOI);
    }
    if (irq < 16u) {
        outb(PIC_MASTER_COMMAND, PIC_EOI);
    }
}

uint8_t pic_master_mask(void) { return master_mask_value; }
uint8_t pic_slave_mask(void) { return slave_mask_value; }
