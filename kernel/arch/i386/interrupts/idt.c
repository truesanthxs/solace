#include "idt.h"
#include "isr.h"

struct idt_entry {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t reserved;
    uint8_t flags;
    uint16_t offset_high;
} __attribute__((packed));

struct idt_pointer {
    uint16_t limit;
    uint32_t base;
} __attribute__((packed));

_Static_assert(sizeof(struct idt_entry) == 8u, "IDT gates must be 8 bytes");
_Static_assert(sizeof(struct idt_pointer) == 6u, "32-bit IDTR operand must be 6 bytes");

static struct idt_entry idt[IDT_ENTRY_COUNT] __attribute__((aligned(16)));
static struct idt_pointer idtr;

extern void (*isr_stub_table[32])(void);
extern void (*irq_stub_table[16])(void);
extern void isr_unhandled(void);
extern void idt_load(const struct idt_pointer *pointer);

void idt_set_gate(uint8_t vector, uint32_t handler, uint16_t selector, uint8_t flags)
{
    struct idt_entry *entry = &idt[vector];
    entry->offset_low = (uint16_t)(handler & 0xFFFFu);
    entry->selector = selector;
    entry->reserved = 0;
    entry->flags = flags;
    entry->offset_high = (uint16_t)(handler >> 16);
}

void idt_initialize(void)
{
    uint32_t vector;
    uint32_t default_handler = (uint32_t)isr_unhandled;

    for (vector = 0; vector < IDT_ENTRY_COUNT; ++vector) {
        idt_set_gate((uint8_t)vector, default_handler,
                     IDT_KERNEL_CODE_SELECTOR, IDT_INTERRUPT_GATE);
    }
    for (vector = 0; vector < 32; ++vector) {
        idt_set_gate((uint8_t)vector, (uint32_t)isr_stub_table[vector],
                     IDT_KERNEL_CODE_SELECTOR, IDT_INTERRUPT_GATE);
    }
    for (vector = 0; vector < 16; ++vector) {
        idt_set_gate((uint8_t)(32u + vector), (uint32_t)irq_stub_table[vector],
                     IDT_KERNEL_CODE_SELECTOR, IDT_INTERRUPT_GATE);
    }

    idtr.limit = (uint16_t)(sizeof(idt) - 1u);
    idtr.base = (uint32_t)idt;
    idt_load(&idtr);
}
