#include "serial.h"
#include "io.h"

#define COM1_BASE       0x03F8u
#define UART_DATA       (COM1_BASE + 0u) /* RBR/THR or divisor low byte. */
#define UART_INTERRUPT  (COM1_BASE + 1u) /* IER or divisor high byte. */
#define UART_FIFO       (COM1_BASE + 2u)
#define UART_LINE_CTRL  (COM1_BASE + 3u)
#define UART_MODEM_CTRL (COM1_BASE + 4u)
#define UART_LINE_STAT  (COM1_BASE + 5u)
#define UART_SCRATCH    (COM1_BASE + 7u)
#define UART_TIMEOUT    100000u

static int uart_ready;

int serial_init(void)
{
    outb(UART_INTERRUPT, 0x00u); /* Disable UART interrupts; polling is used. */
    outb(UART_LINE_CTRL, 0x80u); /* Enable divisor latch. */
    outb(UART_DATA, 0x01u);     /* 115200 baud from the conventional 1.8432 MHz clock. */
    outb(UART_INTERRUPT, 0x00u);
    outb(UART_LINE_CTRL, 0x03u); /* 8 data bits, no parity, one stop bit. */
    outb(UART_FIFO, 0xC7u);     /* Enable FIFO and clear both queues. */
    outb(UART_MODEM_CTRL, 0x0Bu); /* DTR, RTS, and OUT2. */

    if (inb(UART_LINE_STAT) == 0xFFu) {
        uart_ready = 0;
        return -1;
    }

    /* The scratch register readback rejects an unimplemented port decode. */
    outb(UART_SCRATCH, 0x5Au);
    if (inb(UART_SCRATCH) != 0x5Au) {
        uart_ready = 0;
        return -1;
    }
    uart_ready = 1;
    return 0;
}

int serial_is_transmit_empty(void)
{
    uint8_t status;

    if (!uart_ready) {
        return 0;
    }
    status = inb(UART_LINE_STAT);
    return status != 0xFFu && (status & 0x20u) != 0u;
}

int serial_write_char(char character)
{
    uint32_t attempts;

    if (!uart_ready) {
        return -1;
    }
    for (attempts = 0; attempts < UART_TIMEOUT; ++attempts) {
        uint8_t status = inb(UART_LINE_STAT);
        if (status == 0xFFu) {
            uart_ready = 0;
            return -1;
        }
        if ((status & 0x20u) != 0u) {
            outb(UART_DATA, (uint8_t)character);
            return 0;
        }
    }
    return -1;
}

int serial_write_string(const char *string)
{
    char previous = '\0';
    while (*string != '\0') {
        if (*string == '\n' && previous != '\r' && serial_write_char('\r') != 0) {
            return -1;
        }
        if (serial_write_char(*string) != 0) {
            return -1;
        }
        previous = *string;
        ++string;
    }
    return 0;
}

int serial_write_line(const char *string)
{
    if (serial_write_string(string) != 0) {
        return -1;
    }
    return serial_write_string("\n");
}
