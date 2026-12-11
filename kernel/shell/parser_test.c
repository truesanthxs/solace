#include "parser.h"

#include <stdio.h>
#include <string.h>

static int test_empty_and_whitespace(void)
{
    char empty[] = "";
    char spaces[] = " \t  ";
    char *arguments[SHELL_MAX_ARGS];
    size_t count = 99u;

    if (shell_parse(empty, arguments, SHELL_MAX_ARGS, &count) != SHELL_PARSE_OK || count != 0u) return 1;
    if (shell_parse(spaces, arguments, SHELL_MAX_ARGS, &count) != SHELL_PARSE_OK || count != 0u) return 2;
    return 0;
}

static int test_arguments(void)
{
    char line[] = "  meminfo\tdetail  4k ";
    char *arguments[SHELL_MAX_ARGS];
    size_t count = 0u;

    if (shell_parse(line, arguments, SHELL_MAX_ARGS, &count) != SHELL_PARSE_OK || count != 3u) return 1;
    if (strcmp(arguments[0], "meminfo") != 0 || strcmp(arguments[1], "detail") != 0 ||
        strcmp(arguments[2], "4k") != 0) return 2;
    return 0;
}

static int test_argument_limit(void)
{
    char line[SHELL_INPUT_MAX] = "a b c d e f g h";
    char too_many[] = "a b c d e f g h i";
    char *arguments[SHELL_MAX_ARGS];
    size_t count = 0u;

    if (shell_parse(line, arguments, SHELL_MAX_ARGS, &count) != SHELL_PARSE_OK || count != SHELL_MAX_ARGS) return 1;
    if (shell_parse(too_many, arguments, SHELL_MAX_ARGS, &count) != SHELL_PARSE_TOO_MANY_ARGS ||
        count != SHELL_MAX_ARGS) return 2;
    return 0;
}

static int test_invalid_arguments(void)
{
    char line[] = "help";
    char *arguments[SHELL_MAX_ARGS];
    size_t count = 0u;

    if (shell_parse(0, arguments, SHELL_MAX_ARGS, &count) != SHELL_PARSE_INVALID) return 1;
    if (shell_parse(line, 0, SHELL_MAX_ARGS, &count) != SHELL_PARSE_INVALID) return 2;
    if (shell_parse(line, arguments, 0u, &count) != SHELL_PARSE_INVALID) return 3;
    if (shell_parse(line, arguments, SHELL_MAX_ARGS, 0) != SHELL_PARSE_INVALID) return 4;
    return 0;
}

static int test_input_boundaries_and_backspace(void)
{
    struct shell_input_buffer input;
    size_t index;

    shell_input_reset(&input);
    if (shell_input_feed(&input, '\n') != SHELL_INPUT_SUBMIT) return 1;
    if (shell_input_feed(&input, '\b') != SHELL_INPUT_IGNORED) return 2;
    for (index = 0u; index < SHELL_INPUT_MAX - 1u; ++index) {
        if (shell_input_feed(&input, 'x') != SHELL_INPUT_APPENDED) return 3;
    }
    if (input.length != SHELL_INPUT_MAX - 1u || input.text[input.length] != '\0') return 4;
    if (shell_input_feed(&input, 'y') != SHELL_INPUT_IGNORED || !input.overflow) return 5;
    if (shell_input_feed(&input, '\n') != SHELL_INPUT_TOO_LONG) return 6;
    if (shell_input_feed(&input, '\b') != SHELL_INPUT_ERASED || input.overflow ||
        input.length != SHELL_INPUT_MAX - 2u || input.text[input.length] != '\0') return 7;
    return 0;
}

int main(void)
{
    int result;

    result = test_empty_and_whitespace();
    if (result != 0) { fprintf(stderr, "empty/whitespace test failed: %d\n", result); return 1; }
    result = test_arguments();
    if (result != 0) { fprintf(stderr, "argument parsing test failed: %d\n", result); return 1; }
    result = test_argument_limit();
    if (result != 0) { fprintf(stderr, "argument limit test failed: %d\n", result); return 1; }
    result = test_invalid_arguments();
    if (result != 0) { fprintf(stderr, "invalid argument test failed: %d\n", result); return 1; }
    result = test_input_boundaries_and_backspace();
    if (result != 0) { fprintf(stderr, "input boundary/backspace test failed: %d\n", result); return 1; }
    puts("Shell parser tests: PASS");
    return 0;
}
