#include "parser.h"

static int is_space(char character)
{
    return character == ' ' || character == '\t';
}

int shell_parse(char *line, char *arguments[], size_t argument_capacity, size_t *argument_count)
{
    char *cursor;
    size_t count = 0u;

    if (line == 0 || arguments == 0 || argument_count == 0 || argument_capacity == 0u) {
        return SHELL_PARSE_INVALID;
    }

    cursor = line;
    while (*cursor != '\0') {
        while (is_space(*cursor)) ++cursor;
        if (*cursor == '\0') break;
        if (count >= argument_capacity) {
            *argument_count = count;
            return SHELL_PARSE_TOO_MANY_ARGS;
        }

        arguments[count++] = cursor;
        while (*cursor != '\0' && !is_space(*cursor)) ++cursor;
        if (*cursor != '\0') *cursor++ = '\0';
    }

    *argument_count = count;
    return SHELL_PARSE_OK;
}

void shell_input_reset(struct shell_input_buffer *input)
{
    if (input == 0) return;
    input->length = 0u;
    input->overflow = 0;
    input->text[0] = '\0';
}

enum shell_input_result shell_input_feed(struct shell_input_buffer *input, char character)
{
    if (input == 0) return SHELL_INPUT_IGNORED;

    if (character == '\b') {
        input->overflow = 0;
        if (input->length == 0u) return SHELL_INPUT_IGNORED;
        input->text[--input->length] = '\0';
        return SHELL_INPUT_ERASED;
    }
    if (character == '\n') {
        return input->overflow ? SHELL_INPUT_TOO_LONG : SHELL_INPUT_SUBMIT;
    }
    if ((unsigned char)character < 0x20u || (unsigned char)character > 0x7Eu) {
        return SHELL_INPUT_IGNORED;
    }
    if (input->length >= SHELL_INPUT_MAX - 1u) {
        input->overflow = 1;
        return SHELL_INPUT_IGNORED;
    }

    input->text[input->length++] = character;
    input->text[input->length] = '\0';
    return SHELL_INPUT_APPENDED;
}
