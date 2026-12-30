#include "wt59f164.h"
#include "matrix.h"
#include "matrix_guard.h"
#include "pins.h"

_Static_assert(COL_LINES <= 16 && ROW_LINES <= 8, "wiring table too large");

static inline void col_set(uint8_t c, bool on) {
    if (on == (COL_ACTIVE_HIGH != 0)) g_col_pins[c].port->BS = g_col_pins[c].mask;
    else                              g_col_pins[c].port->BR = g_col_pins[c].mask;
}

/* One bit per row line, 1 = key down on the selected column */
static inline uint8_t rows_read(void) {
    uint8_t v = 0;
    for (uint8_t r = 0; r < ROW_LINES; r++) {
        bool high = (g_row_pins[r].port->IN_DATA & g_row_pins[r].mask) != 0;
        if (high == (KEY_READS_HIGH != 0)) v |= (uint8_t)(1U << r);
    }
    return v;
}

/* Row samples captured by Timer3 ISR, one byte per column line */
static volatile uint8_t g_raw_cols[COL_LINES];
static volatile uint8_t g_scan_phase = 0; /* two per column line, then frame ready */

/* Debounced logical 5x14 matrix (bit c of g_matrix[r] = 1 when key (r,c) pressed) */
static uint16_t g_matrix[MATRIX_ROWS];
static uint16_t g_debounce_prev[MATRIX_ROWS];
static uint8_t  g_debounce_cnt[MATRIX_ROWS][MATRIX_COLS];
static matrix_guard_t g_guard;

#define DEBOUNCE_SCANS 2 /* ~14 ms at 7.17 ms/scan; optical switches have no contact bounce */

bool bootmagic_esc_held(void) {
    /* Runs BEFORE USB init. Uses the same wiring table as the normal scan.
     * The key next to Esc must read as up, otherwise the row line itself is
     * stuck and would trap the keyboard in recovery mode at every power-up. */
    uint8_t r = g_keypos[0][0] >> 4, hits = 0;
    uint8_t c[2] = { g_keypos[0][0] & 0x0FU, g_keypos[0][1] & 0x0FU };
    gpio_config_input_floating(g_row_pins[r].port, g_row_pins[r].mask);
    for (uint8_t k = 0; k < 2; k++) {
        gpio_config_output_pp(g_col_pins[c[k]].port, g_col_pins[c[k]].mask, !COL_ACTIVE_HIGH);
    }
    for (uint8_t sample = 0; sample < 8; sample++) {
        bool down[2];
        for (uint8_t k = 0; k < 2; k++) {
            col_set(c[k], true);
            delay_us(200);
            down[k] = (rows_read() >> r) & 1U;
            col_set(c[k], false);
            delay_us(400);
        }
        if (down[0] && !down[1]) hits++;
    }
    return hits >= 6;
}

void matrix_init(void) {
    for (uint8_t c = 0; c < COL_LINES; c++) {
        gpio_config_output_pp(g_col_pins[c].port, g_col_pins[c].mask, !COL_ACTIVE_HIGH);
        g_raw_cols[c] = 0;
    }
    for (uint8_t r = 0; r < ROW_LINES; r++) {
        gpio_config_input_floating(g_row_pins[r].port, g_row_pins[r].mask);
    }

    for (uint8_t r = 0; r < MATRIX_ROWS; r++) {
        g_matrix[r] = 0;
        g_debounce_prev[r] = 0;
        for (uint8_t c = 0; c < MATRIX_COLS; c++) {
            g_debounce_cnt[r][c] = 0;
        }
    }

    g_scan_phase = 0;
    matrix_guard_init(&g_guard);

    /* Start Timer3 (0x202800) */
    TIMER3->CTL    = 0;
    TIMER3->COUNT  = 0;
    TIMER3->PSCL   = 0;
    TIMER3->MAT0A  = 0x0C00UL;          /* First phase: 128 us */
    TIMER3->MOCTL  = 1UL;
    TIMER3->INT_EN = 0x10UL;
    TIMER3->IF_OF  = 0x10UL;
    TIMER3->CTL    = (1UL << 7);
    TIMER3->CTL    = (1UL << 0) | (1UL << 15);
    INT0_0_ENABLE |= INT0_TIMER3_BIT;
}

void matrix_timer3_irq(void) {
    if (!(TIMER3->IF_OF & 0x10UL)) {
        return;
    }
    TIMER3->CTL  &= ~1UL;
    TIMER3->COUNT = 0;

    uint8_t phase = g_scan_phase;
    if (phase >= (COL_LINES * 2)) {
        /* Waiting for main loop to consume completed scan */
        TIMER3->MAT0A = 0x3000UL;
    } else if ((phase & 1U) == 0U) {
        /* Even phase: column on for 128 us (0x0C00 ticks @ 24 MHz) */
        uint8_t col = phase >> 1;
        TIMER3->MAT0A = 0x0C00UL;
        col_set(col, true);
        g_scan_phase = phase + 1;
    } else {
        /* Odd phase: sample rows, column off, wait 384 us (0x2400 ticks) */
        uint8_t col = phase >> 1;
        TIMER3->MAT0A = 0x2400UL;
        g_raw_cols[col] = rows_read();
        col_set(col, false);
        g_scan_phase = phase + 1;
    }

    TIMER3->IF_OF = 0x10UL;
    TIMER3->CTL  |= 1UL;
}

bool matrix_scan(void) {
    if (g_scan_phase < (COL_LINES * 2)) {
        return false;
    }

    uint16_t raw_rows[MATRIX_ROWS] = { 0 };
    /* Only the 61 real keys are looked up. Empty switch positions have nothing
     * blocking their light beam and always read as pressed. */
    for (uint8_t r = 0; r < MATRIX_ROWS; r++) {
        for (uint8_t c = 0; c < MATRIX_COLS; c++) {
            uint8_t pos = g_keypos[r][c];
            if (pos != 0xFFU && ((g_raw_cols[pos & 0x0FU] >> (pos >> 4)) & 1U)) {
                raw_rows[r] |= (uint16_t)(1U << c);
            }
        }
    }
    matrix_guard_filter(&g_guard, raw_rows);

    /* Release Timer3 to start the next scan immediately */
    g_scan_phase = 0;

    bool changed = false;
    for (uint8_t r = 0; r < MATRIX_ROWS; r++) {
        for (uint8_t c = 0; c < MATRIX_COLS; c++) {
            uint16_t bit = (uint16_t)(1U << c);
            bool now = (raw_rows[r] & bit) != 0;
            bool cur = (g_matrix[r] & bit) != 0;
            if (now == cur) {
                g_debounce_cnt[r][c] = 0;
            } else {
                if (++g_debounce_cnt[r][c] >= DEBOUNCE_SCANS) {
                    g_debounce_cnt[r][c] = 0;
                    if (now) g_matrix[r] |= bit;
                    else     g_matrix[r] &= (uint16_t)~bit;
                    changed = true;
                }
            }
        }
        g_debounce_prev[r] = raw_rows[r];
    }
    return changed;
}

uint16_t matrix_get_row(uint8_t row) {
    return (row < MATRIX_ROWS) ? g_matrix[row] : 0;
}
