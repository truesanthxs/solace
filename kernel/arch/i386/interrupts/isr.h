#ifndef SOLACE_I386_ISR_H
#define SOLACE_I386_ISR_H

#include "interrupt_frame.h"
#include "types.h"

typedef void (*irq_handler_t)(void);

int irq_register_handler(uint8_t irq, irq_handler_t handler);
void interrupt_dispatch(struct interrupt_frame *frame);

/* Deliberately fatal diagnostic triggers for separate developer test builds. */
void isr_test_no_error_code(void);
void isr_test_error_code(void);

#endif
