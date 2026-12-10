#ifndef SOLACE_I386_PIT_H
#define SOLACE_I386_PIT_H

#include "types.h"

#define PIT_DEFAULT_FREQUENCY 100u

int pit_initialize(uint32_t frequency_hz);
uint64_t pit_get_ticks(void);
uint32_t pit_get_frequency(void);
uint16_t pit_get_divisor(void);

#endif
