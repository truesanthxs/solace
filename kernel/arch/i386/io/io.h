#ifndef SOLACE_I386_IO_H
#define SOLACE_I386_IO_H

#include "types.h"

/* Write one byte to an x86 I/O port. */
void outb(uint16_t port, uint8_t value);
/* Read one byte from an x86 I/O port. */
uint8_t inb(uint16_t port);
/* Write one 16-bit word to an x86 I/O port. */
void outw(uint16_t port, uint16_t value);
/* Read one 16-bit word from an x86 I/O port. */
uint16_t inw(uint16_t port);
/* Request a short delay on legacy devices that need I/O settling time. */
void io_wait(void);

#endif
