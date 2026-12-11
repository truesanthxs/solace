#ifndef SOLACE_SHELL_H
#define SOLACE_SHELL_H

#include "types.h"

void shell_initialize(int serial_available);
void shell_poll(void);
int shell_self_test(void);

void shell_write(const char *text);
void shell_write_char(char character);
void shell_write_u32(uint32_t value);
void shell_write_u64(uint64_t value);
void shell_write_hex32(uint32_t value);

#endif
