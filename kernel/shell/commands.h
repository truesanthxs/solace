#ifndef SOLACE_SHELL_COMMANDS_H
#define SOLACE_SHELL_COMMANDS_H

#include "types.h"

size_t shell_command_count(void);
int shell_command_is_registered(const char *name);
int shell_execute_command(size_t argument_count, char *arguments[]);

#endif
