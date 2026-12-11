#ifndef SOLACE_SHELL_PARSER_H
#define SOLACE_SHELL_PARSER_H

#include "types.h"

#define SHELL_INPUT_MAX 128u
#define SHELL_MAX_ARGS 8u

enum shell_parse_result {
    SHELL_PARSE_OK = 0,
    SHELL_PARSE_TOO_MANY_ARGS = -1,
    SHELL_PARSE_INVALID = -2
};

enum shell_input_result {
    SHELL_INPUT_IGNORED = 0,
    SHELL_INPUT_APPENDED,
    SHELL_INPUT_ERASED,
    SHELL_INPUT_SUBMIT,
    SHELL_INPUT_TOO_LONG
};

struct shell_input_buffer {
    char text[SHELL_INPUT_MAX];
    size_t length;
    int overflow;
};

int shell_parse(char *line, char *arguments[], size_t argument_capacity, size_t *argument_count);
void shell_input_reset(struct shell_input_buffer *input);
enum shell_input_result shell_input_feed(struct shell_input_buffer *input, char character);

#endif
