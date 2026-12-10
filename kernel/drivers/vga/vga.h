#ifndef SOLACE_VGA_H
#define SOLACE_VGA_H

#include "types.h"

void vga_initialize(void);
void vga_clear(void);
void vga_set_attribute(uint8_t attribute);
void vga_put_char(char character);
void vga_write_string(const char *string);
void vga_write_hex(uint32_t value);
void vga_set_cursor(size_t column, size_t row);

#endif
