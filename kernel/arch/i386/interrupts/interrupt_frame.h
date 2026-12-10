#ifndef SOLACE_I386_INTERRUPT_FRAME_H
#define SOLACE_I386_INTERRUPT_FRAME_H

#include "types.h"

/* Must match interrupts.asm: segment saves, PUSHAD, vector/error, CPU frame. */
struct interrupt_frame {
    uint32_t gs, fs, es, ds;
    uint32_t edi, esi, ebp, saved_esp, ebx, edx, ecx, eax;
    uint32_t vector, error_code;
    uint32_t eip, cs, eflags;
};

_Static_assert(sizeof(struct interrupt_frame) == 68u,
               "interrupt_frame must match the Assembly stack layout");

#endif
