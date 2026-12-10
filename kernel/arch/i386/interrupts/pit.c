#include "pit.h"
#include "isr.h"

#define PIT_INPUT_HZ 1193182u
#define PIT_CHANNEL0 0x40u
#define PIT_COMMAND  0x43u

static volatile uint64_t timer_ticks;
static uint32_t configured_frequency;
static uint16_t configured_divisor;

static void outb(uint16_t port, uint8_t value)
{
    __asm__ volatile ("outb %0, %1" : : "a"(value), "Nd"(port));
}

static void timer_irq_handler(void)
{
    ++timer_ticks;
}

int pit_initialize(uint32_t frequency_hz)
{
    uint32_t divisor;

    if (frequency_hz == 0u || frequency_hz > PIT_INPUT_HZ) {
        return -1;
    }
    /* Round to nearest integer divisor; zero and 65536 need special encoding. */
    divisor = (PIT_INPUT_HZ + frequency_hz / 2u) / frequency_hz;
    if (divisor == 0u || divisor > 65535u) {
        return -1;
    }
    if (irq_register_handler(0u, timer_irq_handler) != 0) {
        return -1;
    }

    configured_frequency = frequency_hz;
    configured_divisor = (uint16_t)divisor;
    timer_ticks = 0;

    /* Channel 0, low/high byte, mode 3 square wave, binary counter. */
    outb(PIT_COMMAND, 0x36u);
    outb(PIT_CHANNEL0, (uint8_t)(divisor & 0xFFu));
    outb(PIT_CHANNEL0, (uint8_t)((divisor >> 8) & 0xFFu));
    return 0;
}

uint64_t pit_get_ticks(void)
{
    uint32_t saved_flags;
    uint64_t result;

    /* A 64-bit read is two 32-bit loads on i386; prevent an IRQ torn read. */
    __asm__ volatile ("pushfl; popl %0; cli" : "=r"(saved_flags) : : "memory");
    result = timer_ticks;
    if ((saved_flags & 0x200u) != 0u) {
        __asm__ volatile ("sti" : : : "memory");
    }
    return result;
}

uint32_t pit_get_frequency(void) { return configured_frequency; }
uint16_t pit_get_divisor(void) { return configured_divisor; }
