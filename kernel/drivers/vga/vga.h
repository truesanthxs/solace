#ifndef SOLACE_VGA_H
#define SOLACE_VGA_H

#include "types.h"

#define VGA_COLOR_BLACK         0x00u
#define VGA_COLOR_BLUE          0x01u
#define VGA_COLOR_GREEN         0x02u
#define VGA_COLOR_CYAN          0x03u
#define VGA_COLOR_RED           0x04u
#define VGA_COLOR_MAGENTA       0x05u
#define VGA_COLOR_BROWN         0x06u
#define VGA_COLOR_LIGHT_GREY    0x07u
#define VGA_COLOR_DARK_GREY     0x08u
#define VGA_COLOR_LIGHT_BLUE    0x09u
#define VGA_COLOR_LIGHT_GREEN   0x0Au
#define VGA_COLOR_LIGHT_CYAN    0x0Bu
#define VGA_COLOR_LIGHT_RED     0x0Cu
#define VGA_COLOR_LIGHT_MAGENTA 0x0Du
#define VGA_COLOR_YELLOW        0x0Eu
#define VGA_COLOR_WHITE         0x0Fu

#define VGA_ATTRIBUTE(foreground, background) \
    ((uint8_t)(((foreground) & 0x0Fu) | (((background) & 0x0Fu) << 4)))

void vga_initialize(void);
void vga_clear(void);
void vga_set_attribute(uint8_t attribute);
void vga_put_char(char character);
void vga_write_string(const char *string);
void vga_write_hex(uint32_t value);
void vga_set_cursor(size_t column, size_t row);
void vga_get_cursor(size_t *column, size_t *row);

#ifdef SOLACE_VGA_TEST
int vga_self_test(void);
#endif

#endif
