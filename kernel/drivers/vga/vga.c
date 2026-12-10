#include "vga.h"

#define VGA_COLUMNS 80u
#define VGA_ROWS 25u
#define VGA_MEMORY_ADDRESS 0xB8000u
#define VGA_MEMORY ((volatile uint16_t *)VGA_MEMORY_ADDRESS)

static size_t cursor_column;
static size_t cursor_row;
static uint8_t current_attribute = 0x0Fu;

static uint16_t make_cell(char character)
{
    return (uint16_t)(uint8_t)character | ((uint16_t)current_attribute << 8);
}

static void clear_row(size_t row)
{
    size_t column;

    for (column = 0; column < VGA_COLUMNS; ++column) {
        VGA_MEMORY[row * VGA_COLUMNS + column] = make_cell(' ');
    }
}

static void advance_line(void)
{
    size_t row;
    size_t cell;

    cursor_column = 0;
    if (cursor_row + 1 < VGA_ROWS) {
        ++cursor_row;
        return;
    }

    for (row = 1; row < VGA_ROWS; ++row) {
        for (cell = 0; cell < VGA_COLUMNS; ++cell) {
            VGA_MEMORY[(row - 1) * VGA_COLUMNS + cell] =
                VGA_MEMORY[row * VGA_COLUMNS + cell];
        }
    }
    clear_row(VGA_ROWS - 1);
}

void vga_set_attribute(uint8_t attribute)
{
    current_attribute = attribute;
}

void vga_clear(void)
{
    size_t cell;

    for (cell = 0; cell < VGA_COLUMNS * VGA_ROWS; ++cell) {
        VGA_MEMORY[cell] = make_cell(' ');
    }
    cursor_column = 0;
    cursor_row = 0;
}

void vga_initialize(void)
{
    current_attribute = 0x0Fu;
    vga_clear();
}

void vga_put_char(char character)
{
    if (character == '\n') {
        advance_line();
        return;
    }
    if (character == '\r') {
        cursor_column = 0;
        return;
    }

    VGA_MEMORY[cursor_row * VGA_COLUMNS + cursor_column] =
        make_cell(character);
    ++cursor_column;
    if (cursor_column >= VGA_COLUMNS) {
        advance_line();
    }
}

void vga_write_string(const char *string)
{
    while (*string != '\0') {
        vga_put_char(*string);
        ++string;
    }
}
