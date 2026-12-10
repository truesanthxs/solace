#include "keyboard.h"
#include "io.h"
#include "isr.h"

#define PS2_DATA_PORT       0x60u
#define PS2_STATUS_COMMAND  0x64u
#define PS2_TIMEOUT         100000u
#define KEYBOARD_QUEUE_SIZE 64u
#define KEYBOARD_QUEUE_MASK (KEYBOARD_QUEUE_SIZE - 1u)

static volatile uint8_t scan_codes[KEYBOARD_QUEUE_SIZE];
static volatile uint8_t scan_head;
static volatile uint8_t scan_tail;
static volatile uint32_t dropped_scans;

static char character_queue[KEYBOARD_QUEUE_SIZE];
static uint8_t character_head;
static uint8_t character_tail;
static uint32_t dropped_characters;

static uint8_t modifiers;
static uint8_t left_shift;
static uint8_t right_shift;
static uint8_t left_control;
static uint8_t right_control;
static uint8_t left_alt;
static uint8_t right_alt;
static uint8_t caps_down;
static uint8_t extended_prefix;
static uint8_t pause_bytes_remaining;

static const char normal_keymap[128] = {
    [0x02] = '1', [0x03] = '2', [0x04] = '3', [0x05] = '4',
    [0x06] = '5', [0x07] = '6', [0x08] = '7', [0x09] = '8',
    [0x0A] = '9', [0x0B] = '0', [0x0C] = '-', [0x0D] = '=',
    [0x0E] = '\b', [0x0F] = '\t',
    [0x10] = 'q', [0x11] = 'w', [0x12] = 'e', [0x13] = 'r',
    [0x14] = 't', [0x15] = 'y', [0x16] = 'u', [0x17] = 'i',
    [0x18] = 'o', [0x19] = 'p', [0x1A] = '[', [0x1B] = ']',
    [0x1C] = '\n', [0x1E] = 'a', [0x1F] = 's', [0x20] = 'd',
    [0x21] = 'f', [0x22] = 'g', [0x23] = 'h', [0x24] = 'j',
    [0x25] = 'k', [0x26] = 'l', [0x27] = ';', [0x28] = '\'',
    [0x29] = '`', [0x2B] = '\\', [0x2C] = 'z', [0x2D] = 'x',
    [0x2E] = 'c', [0x2F] = 'v', [0x30] = 'b', [0x31] = 'n',
    [0x32] = 'm', [0x33] = ',', [0x34] = '.', [0x35] = '/',
    [0x37] = '*', [0x39] = ' '
};

static const char shifted_keymap[128] = {
    [0x02] = '!', [0x03] = '@', [0x04] = '#', [0x05] = '$',
    [0x06] = '%', [0x07] = '^', [0x08] = '&', [0x09] = '*',
    [0x0A] = '(', [0x0B] = ')', [0x0C] = '_', [0x0D] = '+',
    [0x0E] = '\b', [0x0F] = '\t',
    [0x10] = 'Q', [0x11] = 'W', [0x12] = 'E', [0x13] = 'R',
    [0x14] = 'T', [0x15] = 'Y', [0x16] = 'U', [0x17] = 'I',
    [0x18] = 'O', [0x19] = 'P', [0x1A] = '{', [0x1B] = '}',
    [0x1C] = '\n', [0x1E] = 'A', [0x1F] = 'S', [0x20] = 'D',
    [0x21] = 'F', [0x22] = 'G', [0x23] = 'H', [0x24] = 'J',
    [0x25] = 'K', [0x26] = 'L', [0x27] = ':', [0x28] = '"',
    [0x29] = '~', [0x2B] = '|', [0x2C] = 'Z', [0x2D] = 'X',
    [0x2E] = 'C', [0x2F] = 'V', [0x30] = 'B', [0x31] = 'N',
    [0x32] = 'M', [0x33] = '<', [0x34] = '>', [0x35] = '?',
    [0x37] = '*', [0x39] = ' '
};

static int wait_input_empty(void)
{
    uint32_t attempts;
    for (attempts = 0; attempts < PS2_TIMEOUT; ++attempts) {
        uint8_t status = inb(PS2_STATUS_COMMAND);
        if (status == 0xFFu) return 0;
        if ((status & 0x02u) == 0u) return 1;
    }
    return 0;
}

static int wait_output_full(void)
{
    uint32_t attempts;
    for (attempts = 0; attempts < PS2_TIMEOUT; ++attempts) {
        uint8_t status = inb(PS2_STATUS_COMMAND);
        if (status == 0xFFu) return 0;
        if ((status & 0x01u) != 0u) return 1;
    }
    return 0;
}

static void enqueue_scan_code(uint8_t scan_code)
{
    uint8_t head = scan_head;
    uint8_t tail = scan_tail;

    if ((uint8_t)(head - tail) >= KEYBOARD_QUEUE_SIZE) {
        ++dropped_scans; /* Drop newest; the IRQ must never wait for the consumer. */
        return;
    }
    scan_codes[head & KEYBOARD_QUEUE_MASK] = scan_code;
    __asm__ volatile ("" : : : "memory");
    scan_head = (uint8_t)(head + 1u);
}

static void keyboard_irq_handler(void)
{
    uint8_t status = inb(PS2_STATUS_COMMAND);
    uint8_t scan_code;

    if (status == 0xFFu || (status & 0x01u) == 0u) return;
    scan_code = inb(PS2_DATA_PORT);

    /* Discard bytes reported with parity or receive-timeout errors. */
    if ((status & 0xC0u) == 0u) {
        enqueue_scan_code(scan_code);
    }
}

int keyboard_init(void)
{
    uint8_t controller_config;
    uint32_t drained;
    int first_port_disabled = 0;

    scan_head = scan_tail = 0;
    character_head = character_tail = 0;
    dropped_scans = dropped_characters = 0;
    modifiers = left_shift = right_shift = 0;
    left_control = right_control = left_alt = right_alt = 0;
    caps_down = extended_prefix = pause_bytes_remaining = 0;

    /* Register before enabling controller IRQ1; PIC IRQ1 remains masked here. */
    if (irq_register_handler(1u, keyboard_irq_handler) != 0) {
        return -1;
    }
    if (!wait_input_empty()) return -1;
    outb(PS2_STATUS_COMMAND, 0xADu); /* Disable first PS/2 port while configuring. */
    first_port_disabled = 1;
    if (!wait_input_empty()) goto unavailable;

    for (drained = 0; drained < 32u; ++drained) {
        if ((inb(PS2_STATUS_COMMAND) & 0x01u) == 0u) break;
        (void)inb(PS2_DATA_PORT);
    }

    if (!wait_input_empty()) goto unavailable;
    outb(PS2_STATUS_COMMAND, 0x20u); /* Read controller configuration byte. */
    if (!wait_output_full()) goto unavailable;
    controller_config = inb(PS2_DATA_PORT);

    controller_config &= (uint8_t)~0x10u; /* Enable first-port clock. */
    controller_config |= 0x40u;            /* Translate keyboard set 2 to set 1. */
    controller_config &= (uint8_t)~0x01u;  /* Keep IRQ1 disabled until port is ready. */
    if (!wait_input_empty()) goto unavailable;
    outb(PS2_STATUS_COMMAND, 0x60u); /* Write controller configuration byte. */
    if (!wait_input_empty()) goto unavailable;
    outb(PS2_DATA_PORT, controller_config);

    if (!wait_input_empty()) goto unavailable;
    outb(PS2_STATUS_COMMAND, 0xAEu); /* Enable first PS/2 port. */
    first_port_disabled = 0;
    if (!wait_input_empty()) goto unavailable;

    controller_config |= 0x01u; /* IRQ1 now has a registered handler. */
    outb(PS2_STATUS_COMMAND, 0x60u);
    if (!wait_input_empty()) goto unavailable;
    outb(PS2_DATA_PORT, controller_config);
    if (!wait_input_empty()) goto unavailable;
    return 0;

unavailable:
    /* Avoid leaving a present keyboard port disabled after a setup timeout. */
    if (first_port_disabled && wait_input_empty()) {
        outb(PS2_STATUS_COMMAND, 0xAEu);
    }
    return -1;
}

static void enqueue_character(char character)
{
    uint8_t head = character_head;
    uint8_t tail = character_tail;

    if ((uint8_t)(head - tail) >= KEYBOARD_QUEUE_SIZE) {
        ++dropped_characters; /* Drop newest and preserve queued input. */
        return;
    }
    character_queue[head & KEYBOARD_QUEUE_MASK] = character;
    character_head = (uint8_t)(head + 1u);
}

static void update_modifiers(uint8_t code, int released, int extended)
{
    uint8_t *state = 0;

    if (code == 0x2Au && !extended) state = &left_shift;
    else if (code == 0x36u && !extended) state = &right_shift;
    else if (code == 0x1Du) state = extended ? &right_control : &left_control;
    else if (code == 0x38u) state = extended ? &right_alt : &left_alt;
    else if (code == 0x3Au && !extended) {
        if (released) {
            caps_down = 0;
        } else if (!caps_down) {
            modifiers ^= KEYBOARD_MOD_CAPS;
            caps_down = 1;
        }
        return;
    }

    if (state != 0) *state = (uint8_t)!released;
    if (left_shift || right_shift) modifiers |= KEYBOARD_MOD_SHIFT;
    else modifiers &= (uint8_t)~KEYBOARD_MOD_SHIFT;
    if (left_control || right_control) modifiers |= KEYBOARD_MOD_CTRL;
    else modifiers &= (uint8_t)~KEYBOARD_MOD_CTRL;
    if (left_alt || right_alt) modifiers |= KEYBOARD_MOD_ALT;
    else modifiers &= (uint8_t)~KEYBOARD_MOD_ALT;
}

static char translate_scan_code(uint8_t code)
{
    char normal = normal_keymap[code];
    int shift = (modifiers & KEYBOARD_MOD_SHIFT) != 0u;
    int caps = (modifiers & KEYBOARD_MOD_CAPS) != 0u;
    char character;

    if (normal == '\0') return '\0';
    if (normal >= 'a' && normal <= 'z') {
        character = shifted_keymap[code] != '\0' && (shift != caps)
            ? shifted_keymap[code] : normal;
    } else {
        character = shift ? shifted_keymap[code] : normal;
    }
    if ((modifiers & KEYBOARD_MOD_CTRL) != 0u && character >= 'a' && character <= 'z') {
        character = (char)(character - 'a' + 1);
    } else if ((modifiers & KEYBOARD_MOD_CTRL) != 0u && character >= 'A' && character <= 'Z') {
        character = (char)(character - 'A' + 1);
    }
    return character;
}

void keyboard_poll(void)
{
    for (;;) {
        uint8_t tail = scan_tail;
        uint8_t scan_code;
        uint8_t code;
        int released;
        int extended;
        char character;

        if (tail == scan_head) return;
        __asm__ volatile ("" : : : "memory");
        scan_code = scan_codes[tail & KEYBOARD_QUEUE_MASK];
        __asm__ volatile ("" : : : "memory");
        scan_tail = (uint8_t)(tail + 1u);

        if (pause_bytes_remaining != 0u) {
            --pause_bytes_remaining;
            continue;
        }
        if (scan_code == 0xE1u) {
            pause_bytes_remaining = 5u; /* Ignore the remainder of Pause/Break. */
            extended_prefix = 0;
            continue;
        }
        if (scan_code == 0xE0u) {
            extended_prefix = 1;
            continue;
        }

        extended = extended_prefix;
        extended_prefix = 0;
        released = (scan_code & 0x80u) != 0u;
        code = scan_code & 0x7Fu;
        update_modifiers(code, released, extended);
        if (released || extended) continue; /* Unsupported extended keys are ignored. */

        character = translate_scan_code(code);
        if (character != '\0') enqueue_character(character);
    }
}

int keyboard_has_input(void)
{
    keyboard_poll();
    return character_head != character_tail;
}

int keyboard_getchar(void)
{
    int character;
    keyboard_poll();
    if (character_head == character_tail) return -1;
    character = (unsigned char)character_queue[character_tail & KEYBOARD_QUEUE_MASK];
    ++character_tail;
    return character;
}

uint8_t keyboard_get_modifiers(void) { return modifiers; }
uint32_t keyboard_dropped_scan_codes(void) { return dropped_scans; }
uint32_t keyboard_dropped_characters(void) { return dropped_characters; }

#ifdef SOLACE_KEYBOARD_TEST
int keyboard_self_test(void)
{
    uint32_t index;

    scan_head = scan_tail = 0;
    character_head = character_tail = 0;
    dropped_scans = dropped_characters = 0;
    modifiers = left_shift = right_shift = 0;
    left_control = right_control = left_alt = right_alt = 0;
    caps_down = extended_prefix = pause_bytes_remaining = 0;

    /* The IRQ producer queue accepts 64 scans, then drops the newest scan. */
    for (index = 0; index < KEYBOARD_QUEUE_SIZE + 1u; ++index) {
        enqueue_scan_code(0x1Eu); /* Set 1 make code for 'a'. */
    }
    if (dropped_scans != 1u || (uint8_t)(scan_head - scan_tail) != KEYBOARD_QUEUE_SIZE) {
        return 1;
    }

    keyboard_poll();
    if (dropped_characters != 0u ||
        (uint8_t)(character_head - character_tail) != KEYBOARD_QUEUE_SIZE) {
        return 2;
    }
    for (index = 0; index < KEYBOARD_QUEUE_SIZE; ++index) {
        if (keyboard_getchar() != 'a') return 3;
    }
    if (keyboard_getchar() != -1) return 4;

    /* The translated character queue also retains 64 and drops the next. */
    for (index = 0; index < KEYBOARD_QUEUE_SIZE + 1u; ++index) {
        enqueue_character('x');
    }
    if (dropped_characters != 1u ||
        (uint8_t)(character_head - character_tail) != KEYBOARD_QUEUE_SIZE) {
        return 5;
    }
    for (index = 0; index < KEYBOARD_QUEUE_SIZE; ++index) {
        if (keyboard_getchar() != 'x') return 6;
    }
    return keyboard_getchar() == -1 ? 0 : 7;
}
#endif
