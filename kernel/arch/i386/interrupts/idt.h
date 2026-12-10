#ifndef SOLACE_I386_IDT_H
#define SOLACE_I386_IDT_H

#include "types.h"

#define IDT_ENTRY_COUNT 256u
#define IDT_KERNEL_CODE_SELECTOR 0x08u
#define IDT_INTERRUPT_GATE 0x8Eu

void idt_initialize(void);
void idt_set_gate(uint8_t vector, uint32_t handler, uint16_t selector, uint8_t flags);

#endif
