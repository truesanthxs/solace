#include "shell.h"
#include "commands.h"
#include "parser.h"
#include "version.h"
#include "keyboard.h"
#include "serial.h"
#include "vga.h"

static struct shell_input_buffer input_buffer;
static int serial_ready;

void shell_write(const char *text)
{
    vga_write_string(text);
    if (serial_ready) (void)serial_write_string(text);
}

void shell_write_char(char character)
{
    vga_put_char(character);
    if (serial_ready) (void)serial_write_char(character);
}

void shell_write_u32(uint32_t value)
{
    char digits[10];
    size_t count = 0u;

    if (value == 0u) {
        shell_write_char('0');
        return;
    }
    while (value != 0u) {
        digits[count++] = (char)('0' + (value % 10u));
        value /= 10u;
    }
    while (count != 0u) shell_write_char(digits[--count]);
}

static uint32_t divide_u64_by10(uint64_t value, uint64_t *quotient)
{
    uint64_t result = 0u;
    uint32_t remainder = 0u;
    int bit;

    for (bit = 63; bit >= 0; --bit) {
        remainder = remainder * 2u + (uint32_t)((value >> bit) & 1u);
        if (remainder >= 10u) {
            remainder -= 10u;
            result |= (uint64_t)1u << bit;
        }
    }
    *quotient = result;
    return remainder;
}

void shell_write_u64(uint64_t value)
{
    char digits[20];
    size_t count = 0u;

    if (value == 0u) {
        shell_write_char('0');
        return;
    }
    while (value != 0u) {
        uint64_t quotient;
        digits[count++] = (char)('0' + divide_u64_by10(value, &quotient));
        value = quotient;
    }
    while (count != 0u) shell_write_char(digits[--count]);
}

void shell_write_hex32(uint32_t value)
{
    static const char digits[] = "0123456789ABCDEF";
    int shift;

    vga_write_hex(value);
    if (!serial_ready) return;
    (void)serial_write_string("0x");
    for (shift = 28; shift >= 0; shift -= 4) {
        if (serial_write_char(digits[(value >> shift) & 0x0Fu]) != 0) return;
    }
}

static void shell_show_prompt(void)
{
    shell_write("solace> ");
}

static void shell_submit_line(int too_long)
{
    char *arguments[SHELL_MAX_ARGS];
    size_t argument_count = 0u;
    int parse_result;

    vga_put_char('\n');
    if (serial_ready) (void)serial_write_string("\r\n");
    if (too_long) {
        shell_write("Error: command exceeded the 127-character input limit and was discarded.\n");
    } else {
        parse_result = shell_parse(input_buffer.text, arguments, SHELL_MAX_ARGS, &argument_count);
        if (parse_result == SHELL_PARSE_TOO_MANY_ARGS) {
            shell_write("Error: a command may contain at most 8 arguments.\n");
        } else if (parse_result == SHELL_PARSE_INVALID) {
            shell_write("Error: command parsing failed.\n");
        } else {
            (void)shell_execute_command(argument_count, arguments);
        }
    }
    shell_input_reset(&input_buffer);
    shell_show_prompt();
}

void shell_initialize(int serial_available)
{
    shell_input_reset(&input_buffer);
    serial_ready = serial_available;
    shell_write("Solace Operating System v" SOLACE_VERSION "\n");
    shell_write("Type 'help' to see available commands.\n\n");
    shell_show_prompt();
}

void shell_poll(void)
{
    int character;

    keyboard_poll();
    while ((character = keyboard_getchar()) >= 0) {
        enum shell_input_result result =
            shell_input_feed(&input_buffer, (char)(uint8_t)character);
        if (result == SHELL_INPUT_APPENDED) {
            shell_write_char((char)character);
        } else if (result == SHELL_INPUT_ERASED) {
            vga_put_char('\b');
            if (serial_ready) (void)serial_write_string("\b \b");
        } else if (result == SHELL_INPUT_SUBMIT) {
            shell_submit_line(0);
        } else if (result == SHELL_INPUT_TOO_LONG) {
            shell_submit_line(1);
        }
    }
}

int shell_self_test(void)
{
    static const char *const expected_commands[] = {
        "help", "clear", "about", "version", "cpuinfo", "meminfo", "uptime", "reboot"
    };
    char blank[] = " \t ";
    char command_line[] = "  help\tcommands ";
    char full_line[SHELL_INPUT_MAX];
    char *arguments[SHELL_MAX_ARGS];
    struct shell_input_buffer input;
    size_t count = 0u;
    size_t index;

    if (shell_command_count() != sizeof(expected_commands) / sizeof(expected_commands[0])) return 1;
    for (index = 0u; index < shell_command_count(); ++index) {
        if (!shell_command_is_registered(expected_commands[index])) return 2;
    }
    if (shell_parse(blank, arguments, SHELL_MAX_ARGS, &count) != SHELL_PARSE_OK || count != 0u) return 3;
    if (shell_parse(command_line, arguments, SHELL_MAX_ARGS, &count) != SHELL_PARSE_OK ||
        count != 2u || arguments[0][0] != 'h' || arguments[1][0] != 'c') return 4;

    shell_input_reset(&input);
    if (shell_input_feed(&input, '\n') != SHELL_INPUT_SUBMIT) return 5;
    for (index = 0u; index < SHELL_INPUT_MAX - 1u; ++index) {
        if (shell_input_feed(&input, 'x') != SHELL_INPUT_APPENDED) return 6;
    }
    if (shell_input_feed(&input, 'y') != SHELL_INPUT_IGNORED || !input.overflow ||
        shell_input_feed(&input, '\n') != SHELL_INPUT_TOO_LONG) return 7;
    if (shell_input_feed(&input, '\b') != SHELL_INPUT_ERASED || input.overflow ||
        input.length != SHELL_INPUT_MAX - 2u) return 8;
    for (index = 0u; index < SHELL_MAX_ARGS; ++index) full_line[index * 2u] = 'a' + (char)index;
    for (index = 1u; index < SHELL_MAX_ARGS; ++index) full_line[index * 2u - 1u] = ' ';
    full_line[SHELL_MAX_ARGS * 2u - 1u] = '\0';
    if (shell_parse(full_line, arguments, SHELL_MAX_ARGS, &count) != SHELL_PARSE_OK ||
        count != SHELL_MAX_ARGS) return 9;
    for (index = 0u; index <= SHELL_MAX_ARGS; ++index) full_line[index * 2u] = 'a' + (char)index;
    for (index = 1u; index <= SHELL_MAX_ARGS; ++index) full_line[index * 2u - 1u] = ' ';
    full_line[(SHELL_MAX_ARGS + 1u) * 2u - 1u] = '\0';
    if (shell_parse(full_line, arguments, SHELL_MAX_ARGS, &count) != SHELL_PARSE_TOO_MANY_ARGS ||
        count != SHELL_MAX_ARGS) return 10;
    return 0;
}
