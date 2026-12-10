#ifndef SOLACE_SERIAL_H
#define SOLACE_SERIAL_H

int serial_init(void);
int serial_is_transmit_empty(void);
int serial_write_char(char character);
int serial_write_string(const char *string);
int serial_write_line(const char *string);

#endif
