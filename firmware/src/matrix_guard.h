#ifndef MATRIX_GUARD_H
#define MATRIX_GUARD_H

/* Protects the PC from phantom typing if this board is wired differently from
 * the one the pin map was made for. Pure logic, so it can be tested on a PC. */

#include <stdint.h>
#include <stdbool.h>
#include "matrix.h"

#define GUARD_BOOT_FRAMES 32U /* about 0.23 s at 7.17 ms per scan */
#define GUARD_MAX_KEYS    14U /* more keys than this at once is not typing */

typedef struct {
    uint16_t ignore[MATRIX_ROWS]; /* down since power-up, ignored until released */
    uint8_t  boot_frames;
} matrix_guard_t;

static inline void matrix_guard_init(matrix_guard_t *g) {
    for (uint8_t r = 0; r < MATRIX_ROWS; r++) g->ignore[r] = 0;
    g->boot_frames = GUARD_BOOT_FRAMES;
}

static inline void matrix_guard_filter(matrix_guard_t *g, uint16_t rows[MATRIX_ROWS]) {
    uint8_t down = 0;
    for (uint8_t r = 0; r < MATRIX_ROWS; r++) {
        for (uint16_t v = rows[r]; v; v &= (uint16_t)(v - 1U)) down++;
    }
    bool booting = g->boot_frames != 0;
    if (booting) g->boot_frames--;

    for (uint8_t r = 0; r < MATRIX_ROWS; r++) {
        if (booting) g->ignore[r] |= rows[r];
        else         g->ignore[r] &= rows[r];
        if (booting || down > GUARD_MAX_KEYS) rows[r] = 0;
        else rows[r] &= (uint16_t)~g->ignore[r];
    }
}

#endif /* MATRIX_GUARD_H */
