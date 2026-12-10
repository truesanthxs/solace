#ifndef SOLACE_I386_PIC_H
#define SOLACE_I386_PIC_H

#include "types.h"

void pic_initialize(void);
int pic_set_mask(uint8_t irq, int masked);
void pic_send_eoi(uint8_t irq);
uint8_t pic_master_mask(void);
uint8_t pic_slave_mask(void);

#endif
