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
    if (character == '\b') {
        if (cursor_column != 0u) {
            --cursor_column;
        } else if (cursor_row != 0u) {
            --cursor_row;
            cursor_column = VGA_COLUMNS - 1u;
        } else {
            return;
        }
        VGA_MEMORY[cursor_row * VGA_COLUMNS + cursor_column] = make_cell(' ');
        return;
    }
    if (character == '\n') {
        advance_line();
        return;
    }
    if (character == '\r') {
        cursor_column = 0;
        return;
    }
    if (character == '\t') {
        size_t spaces = 4u - (cursor_column & 3u);
        while (spaces-- != 0u) vga_put_char(' ');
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

void vga_write_hex(uint32_t value)
{
    static const char digits[] = "0123456789ABCDEF";
    int shift;

    vga_write_string("0x");
    for (shift = 28; shift >= 0; shift -= 4) {
        vga_put_char(digits[(value >> shift) & 0x0Fu]);
    }
}

void vga_set_cursor(size_t column, size_t row)
{
    if (column >= VGA_COLUMNS || row >= VGA_ROWS) {
        return;
    }
    cursor_column = column;
    cursor_row = row;
}

void vga_get_cursor(size_t *column, size_t *row)
{
    if (column != 0) *column = cursor_column;
    if (row != 0) *row = cursor_row;
}

#ifdef SOLACE_VGA_TEST
static int cell_is(size_t column, size_t row, char character)
{
    return (uint8_t)VGA_MEMORY[row * VGA_COLUMNS + column] == (uint8_t)character;
}

int vga_self_test(void)
{
    vga_initialize();
    vga_put_char('A');
    vga_set_cursor(0u, 1u);
    vga_write_string("string");
    vga_put_char('\n');
    vga_write_string("line");
    vga_set_cursor(0u, 3u);
    vga_write_string("abc\rZ");

    if (!cell_is(0u, 0u, 'A')) return 11;
    if (!cell_is(0u, 1u, 's')) return 12;
    if (!cell_is(0u, 2u, 'l')) return 13;
    if (!cell_is(0u, 3u, 'Z')) return 14;
    vga_put_char('\b');
    vga_put_char('!');
    if (!cell_is(0u, 3u, '!') || !cell_is(1u, 3u, 'b') ||
        !cell_is(2u, 3u, 'c')) return 2;

    vga_clear();
    vga_put_char('\b'); /* Backspace at the origin is safely ignored. */
    vga_put_char('Q');
    if (!cell_is(0u, 0u, 'Q')) return 3;

    vga_set_cursor(2u, 4u);
    vga_set_cursor(VGA_COLUMNS, 4u); /* Rejected; cursor remains within bounds. */
    vga_put_char('X');
    if (!cell_is(2u, 4u, 'X')) return 4;
    vga_set_cursor(0u, 5u);
    vga_set_cursor(0u, VGA_ROWS); /* Rejected without changing the current row. */
    vga_put_char('Y');
    if (!cell_is(0u, 5u, 'Y')) return 5;

    vga_clear();
    vga_set_cursor(0u, 0u);
    vga_write_string("discarded\nscroll survivor");
    vga_set_cursor(0u, VGA_ROWS - 1u);
    vga_put_char('\n'); /* Scroll one row. */
    if (!cell_is(0u, 0u, 's') || !cell_is(6u, 0u, ' ')) return 6;

    vga_clear();
    vga_set_cursor(VGA_COLUMNS - 1u, VGA_ROWS - 1u);
    vga_put_char('X'); /* Bottom-right write scrolls safely into row 24. */
    if (!cell_is(VGA_COLUMNS - 1u, VGA_ROWS - 2u, 'X') ||
        !cell_is(0u, VGA_ROWS - 1u, ' ')) return 7;
    return 0;
}
#endif
