#ifndef PINS_H
#define PINS_H
/* Wiring of board K61B 25-16-K61BU-P02_K1V3, measured on a real keyboard. */
#include "wt59f164.h"
#define PINS_PROVEN 1
#define COL_ACTIVE_HIGH 1
#define KEY_READS_HIGH  1   /* an unpressed key pulls its row low while its column is lit */
#define COL_LINES 14
#define ROW_LINES 5
static const gpio_pin_t g_col_pins[COL_LINES] = {
    { GPIOC, 1UL << 0 },
    { GPIOC, 1UL << 1 },
    { GPIOC, 1UL << 2 },
    { GPIOC, 1UL << 3 },
    { GPIOC, 1UL << 4 },
    { GPIOC, 1UL << 5 },
    { GPIOC, 1UL << 6 },
    { GPIOC, 1UL << 7 },
    { GPIOC, 1UL << 8 },
    { GPIOC, 1UL << 9 },
    { GPIOA, 1UL << 8 },
    { GPIOC, 1UL << 11 },
    { GPIOC, 1UL << 12 },
    { GPIOA, 1UL << 9 },
};
static const gpio_pin_t g_row_pins[ROW_LINES] = {
    { GPIOA, 1UL << 6 },
    { GPIOA, 1UL << 5 },
    { GPIOA, 1UL << 4 },
    { GPIOA, 1UL << 3 },
    { GPIOA, 1UL << 2 },
};
/* [VIA row][VIA column] = (row line << 4) | column line, 0xFF = no key there */
static const uint8_t g_keypos[5][14] = {
    { 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D },
    { 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x1B, 0x1C, 0x1D },
    { 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2C, 0xFF },
    { 0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3A, 0xFF, 0x3B, 0xFF },
    { 0x40, 0x41, 0x42, 0xFF, 0xFF, 0x43, 0xFF, 0xFF, 0xFF, 0x48, 0x49, 0x4A, 0x4B, 0xFF },
};
/* Row switches of the lights, active low, top row first */
static const gpio_pin_t g_led_rows[5] = {
    { GPIOB, 1UL << 5 }, { GPIOB, 1UL << 7 }, { GPIOB, 1UL << 2 }, { GPIOB, 1UL << 10 }, { GPIOB, 1UL << 11 },
};
#endif
