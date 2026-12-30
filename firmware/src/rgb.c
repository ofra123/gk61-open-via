#include "wt59f164.h"
#include "rgb.h"
#include "usb.h"
#include "keymap.h"

/* GK61 lights: three SM16136S chips in a chain (U4, U5, U6), one per colour.
 *   data B12, clock B13, latch B14 (all open-drain), answers B15,
 *   grey clock B6 (Timer2), light power B8 (high = on), row switches g_led_rows (low = on).
 *
 * Each chip has 16 outputs with 16-bit brightness, output n = light n+1 of the row.
 * Clocks while the latch wire is high: 1 store a word (output 15 first), 3 show the stored
 * words, 5 read settings, 11 write settings, 13 restart the brightness counter, 15 unlock settings.
 * Settings bits: 9-4 current, 10 show new words at once, 11 allow the counter restart. */

#define PIN_SDI     (1UL << 12)
#define PIN_DCLK    (1UL << 13)
#define PIN_LE      (1UL << 14)
#define PIN_SDO     (1UL << 15)
#define PIN_GCLK    (1UL << 6)
#define PIN_PWR     (1UL << 8)

#include "pins.h"
#define g_rgb_rows g_led_rows

/* Active framebuffer rendered by rgb_task() and shifted by Timer1 ISR:
 * g_fb[row][col][0..2] = { R, G, B } (0..255) */
static uint8_t g_fb[MATRIX_ROWS][16][3];

/* Persistent RGB configuration (saved in SPI1 U3 0xFF000) */
static rgb_config_t g_cfg;

/* Per-key reactive heat decay (0..255) */
static uint8_t g_reactive[MATRIX_ROWS][MATRIX_COLS];

/* Runtime state */
static uint8_t  g_cur_row = 0;
static bool     g_rgb_ready = false;
static uint32_t g_last_anim_ms = 0;
static uint16_t g_anim_phase = 0;
static uint8_t  g_last_mode = RGB_EFFECT_RAINBOW_WAVE;
static uint32_t g_last_key_ms;

/* USB gives 500 mA: a row may use at most 55 % of "every light fully white" (single colours are untouched) */
#define ROW_LIMIT (14UL * 3UL * 255UL * 55UL / 100UL)
static uint16_t g_row_scale[MATRIX_ROWS];            /* 256 = no limit */

/* Test pattern from the PC (test build only): which outputs of each chip are on, and in which rows */
static bool     g_test_on = false;
static uint16_t g_test[3], g_test_level;
static uint8_t  g_test_rows;
#ifdef LIGHT_PROBE
static uint16_t g_isr_us;            /* time one row update takes */
static void rgb_test_timeout(void);
#endif

/* Extra wait per clock edge, chosen at start-up by echoing patterns through the chips */
#define WAIT_MAX 3U                   /* more would leave too little time for keys and USB */
static uint8_t g_wait;
static uint8_t g_flags = 1;          /* 1 restart the counter for each row, 2 store + show in one */
static uint16_t g_chip_cfg[3], g_chip_was[3];
static uint8_t g_selftest = 0xFF;    /* 0 = fine at full speed */
/* What each output drives: light * 4 + colour (0 R, 1 G, 2 B), 0xFF = nothing. Chip 2 gets the first 16 bits.
 * Chip 0 is red, chip 1 green, chip 2 blue. */
#define L(n, c) (uint8_t)((n) * 4 + (c))
#define CHIP(c) { L(1,c), L(2,c), L(3,c), L(4,c), L(5,c), L(6,c), L(7,c), L(8,c), L(9,c), L(10,c), L(11,c), L(12,c), L(13,c), L(14,c), 0xFF, 0xFF }
static uint8_t g_map[3][16] = { CHIP(0), CHIP(1), CHIP(2) };

static inline void edge_wait(void) { for (uint8_t i = g_wait; i; i--) __asm__ volatile("nop"); }
static inline void dclk_hi(void) { GPIOB->BS = PIN_DCLK; edge_wait(); }
static inline void dclk_lo(void) { GPIOB->BR = PIN_DCLK; edge_wait(); }
static inline void le_hi(void)   { GPIOB->BS = PIN_LE; edge_wait(); }
static inline void le_lo(void)   { GPIOB->BR = PIN_LE; edge_wait(); }

static void hsv_to_rgb(uint8_t h, uint8_t s, uint8_t v, uint8_t *r, uint8_t *g, uint8_t *b) {
    if (s == 0) {
        *r = v; *g = v; *b = v;
        return;
    }
    uint8_t region = (uint8_t)(h / 43U);
    uint8_t rem    = (uint8_t)((h - region * 43U) * 6U);
    uint8_t p = (uint8_t)(((uint16_t)v * (255U - s)) >> 8);
    uint8_t q = (uint8_t)(((uint16_t)v * (255U - (((uint16_t)s * rem) >> 8))) >> 8);
    uint8_t t = (uint8_t)(((uint16_t)v * (255U - (((uint16_t)s * (255U - rem)) >> 8))) >> 8);

    switch (region) {
        case 0:  *r = v; *g = t; *b = p; break;
        case 1:  *r = q; *g = v; *b = p; break;
        case 2:  *r = p; *g = v; *b = t; break;
        case 3:  *r = p; *g = q; *b = v; break;
        case 4:  *r = t; *g = p; *b = v; break;
        default: *r = v; *g = p; *b = q; break;
    }
}

static void sm_pulse_le(uint8_t clks) {
    dclk_lo();
    le_hi();
    for (uint8_t i = 0; i < clks; i++) {
        dclk_lo();
        dclk_hi();
    }
    dclk_lo();
    le_lo();
}

/* Shift one word into each chip; the latch wire is high for the last `clks` clocks */
static void sm_shift(const uint16_t w[3], uint8_t clks) {
    uint8_t left = 48;
    for (int8_t chip = 2; chip >= 0; chip--) {
        uint16_t v = w[chip];
        for (uint8_t b = 0; b < 16; b++) {
            if (v & 0x8000U) { GPIOB->BR = PIN_DCLK; GPIOB->BS = PIN_SDI; } else { GPIOB->BR = PIN_DCLK | PIN_SDI; }
            edge_wait();
            if (left == clks) le_hi();
            dclk_hi();
            v = (uint16_t)(v << 1);
            left--;
        }
    }
    dclk_lo();
    le_lo();
}

/* Clock out what the chips hold (slowly: the answer wire has only a weak pull-up) */
static void sm_unload(uint16_t out[3]) {
    for (int8_t chip = 2; chip >= 0; chip--) {
        uint16_t w = 0;
        for (uint8_t b = 0; b < 16; b++) {
            dclk_lo();
            delay_us(2);
            w = (uint16_t)((w << 1) | ((GPIOB->IN_DATA & PIN_SDO) ? 1U : 0U));
            dclk_hi();
        }
        out[chip] = w;
    }
    dclk_lo();
}

static void sm_read_config(uint16_t out[3]) {
    sm_pulse_le(5);
    sm_unload(out);
}

/* Do 48 bits come back unchanged at the current speed? */
static bool sm_echo_ok(void) {
    static const uint16_t pat[4][3] = { { 0x5555, 0xAAAA, 0x0F0F }, { 0xFFFF, 0x0001, 0x8000 }, { 0x1234, 0xFEDC, 0x00FF }, { 0x0000, 0xFFFF, 0x6996 } };
    for (uint8_t n = 0; n < 32; n++) {
        const uint16_t *p = pat[n & 3U];
        uint16_t got[3];
        sm_shift(p, 0);
        sm_unload(got);
        if (got[0] != p[0] || got[1] != p[1] || got[2] != p[2]) return false;
    }
    return true;
}

static void sm_find_speed(void) {
    for (g_wait = 0; g_wait < WAIT_MAX && !sm_echo_ok(); g_wait++) { }
    g_selftest = g_wait < WAIT_MAX ? g_wait : 0xFFU;
    if (g_wait && g_wait < WAIT_MAX) g_wait++;       /* some room to spare */
}

/* Keep the current setting as found; only change when new words are shown */
static void sm_configure(uint16_t bits) {
    /* Only if the chips answer as expected: a misread value could raise the light current */
    for (uint8_t i = 0; i < 3; i++) if (g_selftest == 0xFFU || (g_chip_was[i] & 0x03FFU) != 0x0300U) return;
    for (uint8_t i = 0; i < 3; i++) g_chip_cfg[i] = (uint16_t)((g_chip_was[i] & 0x03FFU) | bits);
    sm_pulse_le(15);
    sm_shift(g_chip_cfg, 11);
    sm_read_config(g_chip_cfg);
}

void rgb_reset_defaults(void) {
    g_cfg.mode       = RGB_EFFECT_RAINBOW_WAVE;
    g_cfg.brightness = 110;
    g_cfg.speed      = 128;
    g_cfg.hue        = 135; /* Cyan */
    g_cfg.sat        = 255;
    g_cfg.caps_hue   = 0;   /* Pure Red */
    g_cfg.caps_sat   = 255;
    g_cfg.hue2       = 213; /* Magenta */
    g_cfg.sat2       = 255;
    g_cfg.reverse    = 0;
    g_cfg.idle_minutes = 0;
    g_cfg.caps_style = 0;
    g_cfg.show_layer = 1;
    for (uint8_t r = 0; r < MATRIX_ROWS; r++) {
        for (uint8_t c = 0; c < MATRIX_COLS; c++) {
            g_reactive[r][c] = 0;
        }
    }
}

void rgb_init(void) {
    /* The no-lights and light test builds saved all zeros: start with the defaults instead */
    if (!(g_cfg.mode | g_cfg.brightness | g_cfg.speed | g_cfg.sat | g_cfg.caps_sat)) rgb_reset_defaults();

    /* 1. Power enable rail (GPIOB8 HIGH) */
    gpio_config_output_pp(GPIOB, PIN_PWR, true);

    /* 2. Chip wires (B12/B13/B14 open-drain, B15 pull-up input) */
    gpio_config_output_od(GPIOB, PIN_SDI | PIN_DCLK | PIN_LE, false);
    gpio_config_input_pullup(GPIOB, PIN_SDO);

    /* 3. Five active-LOW row MOSFETs initialized OFF (HIGH) */
    for (uint8_t r = 0; r < MATRIX_ROWS; r++) {
        gpio_config_output_od(g_rgb_rows[r].port, g_rgb_rows[r].mask, true);
    }

    /* 4. Timer2 GCLK output on GPIOB6 */
    GPIOB->ACT &= ~PIN_GCLK;
    TIMER2->CTL   = 0;
    TIMER2->MCTL  = 3UL;
    TIMER2->MOCTL = 1UL;
    TIMER2->MAT0A = 0UL;
    TIMER2->CTL   = (1UL << 7);
    TIMER2->CTL   = (1UL << 0);
    TIMER2->CTL  |= (1UL << 15);

    /* 5. Chips: find a speed that works, then show new words at once and allow counter restarts */
    delay_ms(100);
    sm_find_speed();
    sm_read_config(g_chip_was);
    sm_configure(0x0C00U);

    if (g_cfg.mode >= RGB_EFFECT_COUNT) g_cfg.mode = RGB_EFFECT_RAINBOW_WAVE;
    if (g_cfg.mode != RGB_EFFECT_OFF) g_last_mode = g_cfg.mode;
    g_last_anim_ms = g_last_key_ms = timer_read_ms();
    g_rgb_ready = true;

    /* 6. Start Timer1 @ 1.667 ms (0x9C40 ticks @ 24 MHz = 120 Hz across 5 rows) */
    TIMER1->CTL    = 0;
    TIMER1->COUNT  = 0;
    TIMER1->PSCL   = 0;
    TIMER1->MAT0A  = 0x9C40UL;
    TIMER1->MOCTL  = 1UL;
    TIMER1->INT_EN = 0x10UL;
    TIMER1->IF_OF  = 0x10UL;
    TIMER1->CTL    = (1UL << 7);
    TIMER1->CTL    = (1UL << 0);
    TIMER1->CTL   |= (1UL << 15);
    INT0_0_ENABLE |= INT0_TIMER1_BIT;
}

static const uint8_t k_x[MATRIX_ROWS][14] = { /* across, 16 per key width */
    {   8,  24,  40,  56,  72,  88, 104, 120, 136, 152, 168, 184, 200, 224 },
    {  12,  32,  48,  64,  80,  96, 112, 128, 144, 160, 176, 192, 208, 228 },
    {  14,  36,  52,  68,  84, 100, 116, 132, 148, 164, 180, 196, 222, 232 },
    {  18,  44,  60,  76,  92, 108, 124, 140, 156, 172, 188, 218, 218, 232 },
    {  10,  30,  50, 110, 110, 110, 110, 110, 110, 170, 190, 210, 230, 232 },
};
static const uint8_t k_angle[MATRIX_ROWS][14] = { /* direction from the middle, 256 = full turn */
    { 145, 148, 151, 155, 161, 169, 180, 192, 204, 215, 223, 229, 233, 237 },
    { 137, 140, 142, 145, 151, 161, 180, 204, 223, 233, 239, 242, 244, 247 },
    { 128, 128, 128, 128, 128, 128, 128,   0,   0,   0,   0,   0,   0,   0 },
    { 118, 115, 112, 107,  98,  82,  58,  37,  25,  19,  15,  10,  10,   9 },
    { 110, 107, 102,  72,  72,  72,  72,  72,  72,  32,  26,  21,  18,  17 },
};
static const uint8_t k_dist[MATRIX_ROWS][14] = { /* distance from the middle */
    { 246, 218, 190, 164, 140, 121, 107, 102, 107, 121, 140, 164, 190, 232 },
    { 222, 183, 153, 123,  95,  70,  54,  54,  70,  95, 123, 153, 183, 222 },
    { 212, 168, 136, 104,  72,  40,   8,  24,  56,  88, 120, 152, 204, 224 },
    { 210, 160, 130, 102,  76,  57,  52,  65,  88, 116, 145, 203, 203, 230 },
    { 243, 207, 173, 104, 104, 104, 104, 104, 104, 143, 173, 207, 243, 246 },
};

static uint8_t  g_glow[MATRIX_ROWS][14];            /* fading lights of twinkle, rain, heat map, cross */
static uint8_t  g_glow_hue[MATRIX_ROWS][14];
static struct { uint8_t x, y, hue; uint16_t age; } g_ripple[6];     /* age 0 = free */
static uint8_t  g_ripple_next, g_frame, g_row_todo = MATRIX_ROWS;
static bool     g_idle, g_overlay;                  /* overlay: show even if the effect is off or dim */
static volatile uint16_t g_scale;                   /* brightness the timer uses */

static uint8_t rnd(void) {
    static uint32_t s = 0x6B8B4567UL;
    s ^= s << 13; s ^= s >> 17; s ^= s << 5;
    return (uint8_t)(s >> 11);
}
static uint8_t scale8(uint8_t a, uint8_t b) { return (uint8_t)(((uint16_t)a * (uint16_t)(b + 1U)) >> 8); }
static uint8_t sub8(uint8_t a, uint8_t b) { return a > b ? (uint8_t)(a - b) : 0U; }
static uint8_t add8(uint8_t a, uint8_t b) { uint16_t s = (uint16_t)(a + b); return s > 255U ? 255U : (uint8_t)s; }
/* 0..255..0 over one turn, with soft ends */
static uint8_t wave8(uint8_t x) {
    uint32_t v = (x < 128U) ? (uint32_t)x * 2U : (uint32_t)(255U - x) * 2U;
    return (uint8_t)((v * v * (765U - 2U * v)) >> 16);
}
/* Which key sits over a light. Space is one key but has several light positions. The keys right of it are
 * Alt, Win, Ctrl, Fn from left to right, wired as columns 9, 11, 12, 10. light_of is the way back. */
static uint8_t key_of(uint8_t r, uint8_t i) {
    if (r != 4 || i < 3 || i == 9 || i > 12) return i;
    return i <= 8 ? 5U : i == 12 ? 10U : (uint8_t)(i + 1U);
}
static uint8_t light_of(uint8_t r, uint8_t c) {
    if (r != 4 || c < 10 || c > 12) return c;
    return c == 10 ? 12U : (uint8_t)(c - 1U);
}

void rgb_notify_keypress(uint8_t row, uint8_t col) {
    g_last_key_ms = timer_read_ms();
    if (row >= MATRIX_ROWS || col >= MATRIX_COLS) return;
    g_reactive[row][col] = 255;
    if (g_cfg.mode == RGB_EFFECT_KEY_RIPPLE || g_cfg.mode == RGB_EFFECT_KEY_RIPPLE_RAINBOW) {
        g_ripple[g_ripple_next].x = k_x[row][light_of(row, col)];
        g_ripple[g_ripple_next].y = (uint8_t)(row * 16U);
        g_ripple[g_ripple_next].hue = rnd();
        g_ripple[g_ripple_next].age = 1;
        g_ripple_next = (uint8_t)((g_ripple_next + 1U) % 6U);
    } else if (g_cfg.mode == RGB_EFFECT_KEY_CROSS) {
        for (uint8_t i = 0; i < 14; i++) g_glow[row][i] = 255;
        for (uint8_t r = 0; r < MATRIX_ROWS; r++) for (uint8_t i = 0; i < 14; i++) {
            uint8_t a = k_x[r][i], b = k_x[row][light_of(row, col)];
            if ((a > b ? a - b : b - a) <= 9) g_glow[r][i] = 255;
        }
    } else if (g_cfg.mode == RGB_EFFECT_KEY_HEATMAP) {
        for (uint8_t r = 0; r < MATRIX_ROWS; r++) for (uint8_t i = 0; i < 14; i++) {
            uint8_t a = k_x[r][i], b = k_x[row][light_of(row, col)], dy = (uint8_t)(r > row ? r - row : row - r);
            uint8_t dx = (uint8_t)(a > b ? a - b : b - a);
            if (r == row && key_of(r, i) == col) g_glow[r][i] = add8(g_glow[r][i], 44);
            else if (dx <= 18 && dy <= 1) g_glow[r][i] = add8(g_glow[r][i], 12);
        }
    }
}

/* Once per frame: move everything that has a memory */
static void step_state(uint8_t speed) {
    uint8_t dec = (uint8_t)(2U + (speed >> 4)), m = g_cfg.mode;
    for (uint8_t r = 0; r < MATRIX_ROWS; r++) {
        uint16_t held = matrix_get_row(r);
        for (uint8_t c = 0; c < MATRIX_COLS; c++)
            g_reactive[r][c] = ((held >> c) & 1U) ? 255U : sub8(g_reactive[r][c], dec);
    }
    if (m == RGB_EFFECT_TWINKLE || m == RGB_EFFECT_TWINKLE_RAINBOW) {
        for (uint8_t r = 0; r < MATRIX_ROWS; r++) for (uint8_t i = 0; i < 14; i++) g_glow[r][i] = sub8(g_glow[r][i], (uint8_t)(1U + (speed >> 5)));
        if (rnd() < 40U + (speed >> 1)) { uint8_t r = rnd() % MATRIX_ROWS, i = rnd() % 14U; if (!g_glow[r][i]) { g_glow[r][i] = 255; g_glow_hue[r][i] = rnd(); } }
    } else if (m == RGB_EFFECT_KEY_CROSS) {
        for (uint8_t r = 0; r < MATRIX_ROWS; r++) for (uint8_t i = 0; i < 14; i++) g_glow[r][i] = sub8(g_glow[r][i], dec);
    } else if (m == RGB_EFFECT_KEY_HEATMAP) {
        if ((g_frame & 15U) == 0) for (uint8_t r = 0; r < MATRIX_ROWS; r++) for (uint8_t i = 0; i < 14; i++) g_glow[r][i] = sub8(g_glow[r][i], (uint8_t)(1U + (speed >> 6)));
    } else if (m == RGB_EFFECT_DIGITAL_RAIN) {
        /* 255 = head of a drop; it moves down one row at a time and leaves a fading tail */
        static uint8_t wait;
        uint8_t every = (uint8_t)(10U - (speed >> 5));
        for (uint8_t r = 0; r < MATRIX_ROWS; r++) for (uint8_t i = 0; i < 14; i++) if (g_glow[r][i] < 255U) g_glow[r][i] = sub8(g_glow[r][i], (uint8_t)(2U + (speed >> 5)));
        if (++wait >= every) {
            wait = 0;
            for (int8_t r = MATRIX_ROWS - 1; r >= 0; r--) for (uint8_t i = 0; i < 14; i++) if (g_glow[r][i] == 255U) {
                g_glow[r][i] = 190;
                if (r + 1 < MATRIX_ROWS) g_glow[r + 1][i] = 255;
            }
            if (rnd() < 150U) g_glow[0][rnd() % 14U] = 255;
        }
    } else if (m == RGB_EFFECT_FIRE) {
        for (uint8_t i = 0; i < 14; i++) {
            for (uint8_t r = 0; r + 1U < MATRIX_ROWS; r++) {
                uint8_t below = g_glow[r + 1][i], side = g_glow[r + 1][(i + (rnd() & 1U ? 1U : 13U)) % 14U];
                uint8_t want = sub8((uint8_t)((below * 3U + side) >> 2), (uint8_t)(18U + (rnd() & 31U)));
                g_glow[r][i] = (uint8_t)((g_glow[r][i] * 3U + want) >> 2);
            }
            if ((rnd() & 3U) == 0) g_glow[MATRIX_ROWS - 1][i] = (uint8_t)(150U + (rnd() % 106U));
        }
    }
    for (uint8_t k = 0; k < 6; k++) if (g_ripple[k].age) {
        g_ripple[k].age = (uint16_t)(g_ripple[k].age + 2U + (speed >> 5));
        if (g_ripple[k].age > 300U) g_ripple[k].age = 0;
    }
}

static void mix(uint8_t k, uint8_t *R, uint8_t *G, uint8_t *B) {    /* k 0 = first color, 255 = second */
    uint8_t a[3], b[3];
    hsv_to_rgb(g_cfg.hue, g_cfg.sat, 255, &a[0], &a[1], &a[2]);
    hsv_to_rgb(g_cfg.hue2, g_cfg.sat2, 255, &b[0], &b[1], &b[2]);
    *R = add8(scale8(a[0], (uint8_t)(255U - k)), scale8(b[0], k));
    *G = add8(scale8(a[1], (uint8_t)(255U - k)), scale8(b[1], k));
    *B = add8(scale8(a[2], (uint8_t)(255U - k)), scale8(b[2], k));
}

/* i = light 0..13 from the left; t = 0..255 running with the speed setting */
static void compute_key_rgb(uint8_t r, uint8_t i, uint8_t t, uint8_t *R, uint8_t *G, uint8_t *B) {
    uint8_t x = k_x[r][i], y = (uint8_t)(r * 16U), heat = g_reactive[r][key_of(r, i)], glow = g_glow[r][i];
    uint8_t h = g_cfg.hue, s = g_cfg.sat, v = 255;
    switch (g_cfg.mode) {
        case RGB_EFFECT_SOLID: break;
        case RGB_EFFECT_BREATHING: v = wave8(t); if (v < 12U) v = 12U; break;
        case RGB_EFFECT_RAINBOW_CYCLE: h = t; s = 255; break;
        case RGB_EFFECT_RAINBOW_WAVE: h = (uint8_t)(t - x - (y >> 1)); s = 255; break;
        case RGB_EFFECT_REACTIVE: v = heat; break;
        case RGB_EFFECT_RAINBOW_STILL: h = (uint8_t)(x + (g_cfg.reverse ? 128U : 0U)); s = 255; break;
        case RGB_EFFECT_RAINBOW_VERTICAL: h = (uint8_t)(t + r * 40U); s = 255; break;
        case RGB_EFFECT_RAINBOW_PINWHEEL: h = (uint8_t)(k_angle[r][i] + t); s = 255; break;
        case RGB_EFFECT_RAINBOW_CENTER: h = (uint8_t)(k_dist[r][i] - t); s = 255; break;
        case RGB_EFFECT_RAINBOW_BREATHING: v = wave8(t); h = (uint8_t)((g_anim_phase >> 10) * 43U); s = 255; break;
        case RGB_EFFECT_TWO_COLOR_FADE: mix(g_cfg.reverse ? (uint8_t)(240U - x) : x, R, G, B); return;
        case RGB_EFFECT_TWO_COLOR_WAVE: mix(wave8((uint8_t)(t + x)), R, G, B); return;
        case RGB_EFFECT_TWO_COLOR_SWIRL: mix(wave8((uint8_t)(k_angle[r][i] + t)), R, G, B); return;
        case RGB_EFFECT_SCANNER: {
            uint8_t at = (t < 128U) ? (uint8_t)(t * 2U) : (uint8_t)((255U - t) * 2U), d = (uint8_t)(at > x ? at - x : x - at);
            v = (d < 48U) ? (uint8_t)(255U - d * 5U) : 0U; break;
        }
        case RGB_EFFECT_CHASE: {            /* one light runs along every row, back and forth, with a tail */
            uint8_t n = (uint8_t)(r * 14U + ((r & 1U) ? 13U - i : i)), head = (uint8_t)(((uint16_t)t * 80U) >> 8);
            uint8_t behind = (head >= n) ? (uint8_t)(head - n) : 255U;
            v = (behind < 10U) ? (uint8_t)(255U - behind * 25U) : 0U; break;
        }
        case RGB_EFFECT_TWINKLE: v = glow; break;
        case RGB_EFFECT_TWINKLE_RAINBOW: v = glow; h = g_glow_hue[r][i]; s = 255; break;
        case RGB_EFFECT_DIGITAL_RAIN: if (glow == 255U) s = scale8(s, 90); else v = scale8(glow, glow); break;
        case RGB_EFFECT_FIRE: h = (uint8_t)(glow >> 3); s = 255; v = glow; break;
        case RGB_EFFECT_OCEAN: {
            uint8_t w = (uint8_t)((wave8((uint8_t)(x + t)) + wave8((uint8_t)(y * 3U - t * 2U))) >> 1);
            h = (uint8_t)(120U + (w >> 2)); s = 255; v = (uint8_t)(70U + scale8(w, 185)); break;
        }
        case RGB_EFFECT_AURORA: {
            uint8_t w = wave8((uint8_t)((x >> 1) + t + y)), z = wave8((uint8_t)(x - t * 2U));
            h = (uint8_t)(80U + scale8(w, 130)); s = 255; v = (uint8_t)(40U + scale8(z, 215)); break;
        }
        case RGB_EFFECT_KEY_RAINBOW: v = heat; h = (uint8_t)(x + t); s = 255; break;
        case RGB_EFFECT_KEY_FLASH: mix(heat, R, G, B); return;
        case RGB_EFFECT_KEY_CROSS: v = glow; break;
        case RGB_EFFECT_KEY_RIPPLE:
        case RGB_EFFECT_KEY_RIPPLE_RAINBOW:
            v = 0;
            for (uint8_t k = 0; k < 6; k++) if (g_ripple[k].age) {
                uint16_t dx = (uint16_t)(g_ripple[k].x > x ? g_ripple[k].x - x : x - g_ripple[k].x), dy = (uint16_t)(g_ripple[k].y > y ? g_ripple[k].y - y : y - g_ripple[k].y);
                uint16_t d = (uint16_t)(dx > dy ? dx + (dy >> 1) : dy + (dx >> 1)), a = g_ripple[k].age, off = (uint16_t)(a > d ? a - d : d - a);
                if (off < 28U) { uint8_t q = scale8((uint8_t)(255U - off * 9U), (uint8_t)(255U - (a > 250U ? 250U : a))); if (q > v) { v = q; if (g_cfg.mode == RGB_EFFECT_KEY_RIPPLE_RAINBOW) { h = g_ripple[k].hue; s = 255; } } }
            }
            break;
        case RGB_EFFECT_KEY_HEATMAP: h = (uint8_t)(170U - scale8(glow, 170)); s = 255; v = glow < 8U ? 0U : add8(glow, 60); break;
        case RGB_EFFECT_GAMING: {           /* WASD, arrows and Esc in the second color, the rest dim */
            bool on = (r == 1 && i == 2) || (r == 2 && i >= 1 && i <= 3) || (r == 0 && i == 0) || (r == 3 && i == 10) || (r == 4 && (i == 9 || i == 11 || i == 12));
            if (on) { h = g_cfg.hue2; s = g_cfg.sat2; } else v = 60;
            break;
        }
        default: v = 0; break;
    }
    hsv_to_rgb(h, s, v, R, G, B);
}

static void render_row(uint8_t r) {
    uint8_t t = (uint8_t)(g_anim_phase >> 2), layers = keymap_active_layers();
    if (g_cfg.reverse) t = (uint8_t)(255U - t);
    bool caps_all = g_cfg.caps_style == 1 && (usb_get_kbd_leds() & 0x02U);
    bool hint = g_cfg.show_layer && layers;
    uint32_t sum = 0;
    for (uint8_t i = 0; i < 14; i++) {
        uint8_t R = 0, G = 0, B = 0;
        if (hint) {
            uint8_t has = keymap_layer_has_key(layers, r, key_of(r, i));
            if (has == 2U) R = 255;             /* Windows key lock is on: red */
            else if (has) hsv_to_rgb(g_cfg.hue2, g_cfg.sat2, 255, &R, &G, &B);
        } else if (caps_all) {
            hsv_to_rgb(g_cfg.caps_hue, g_cfg.caps_sat, 255, &R, &G, &B);
        } else if (!g_idle) {
            compute_key_rgb(r, i, t, &R, &G, &B);
        }
        g_fb[r][i + 1][0] = R; g_fb[r][i + 1][1] = G; g_fb[r][i + 1][2] = B;
        sum += (uint32_t)R + G + B;
    }
    g_row_scale[r] = (sum > ROW_LIMIT) ? (uint16_t)(ROW_LIMIT * 256UL / sum) : 256U;
    if (r == 0) {
        g_overlay = hint || caps_all;
        uint8_t b = (g_cfg.mode == RGB_EFFECT_OFF || g_idle) ? 0U : g_cfg.brightness;
        g_scale = (g_overlay && b < 100U) ? 100U : b;
    }
}

/* One frame about every 16 ms, one row per call so keys and USB never wait long */
void rgb_task(void) {
    if (!g_rgb_ready) return;
#ifdef LIGHT_PROBE
    rgb_test_timeout();
#endif
    if (g_row_todo < MATRIX_ROWS) { render_row(g_row_todo++); return; }
    uint32_t now = timer_read_ms();
    if ((uint32_t)(now - g_last_anim_ms) < 16U) return;
    g_last_anim_ms = now;
    g_frame++;
    g_anim_phase = (uint16_t)(g_anim_phase + 1U + (g_cfg.speed >> 4));
    g_idle = g_cfg.idle_minutes && (uint32_t)(now - g_last_key_ms) >= (uint32_t)g_cfg.idle_minutes * 60000UL;
    step_state(g_cfg.speed);
    g_row_todo = 0;
}

void rgb_timer1_irq(void) {
    if (!(TIMER1->IF_OF & 0x10UL)) return;
    TIMER1->IF_OF = 0x10UL;              /* the counter restarts by itself, so rows change at a steady pace */
    if (!g_rgb_ready) return;

    uint8_t prev = g_cur_row;
    uint8_t next = (uint8_t)((prev + 1U) % MATRIX_ROWS);
    g_cur_row = next;

    /* scale 0..255 * 0..255 -> 16-bit brightness */
    uint16_t scale = (uint16_t)(((uint32_t)g_scale * g_row_scale[next]) >> 8);
    bool caps_override = (next == 2) && g_cfg.caps_style == 0 && ((usb_get_kbd_leds() & 0x02U) != 0);
    uint8_t cap[3] = { 0, 0, 0 };
    uint16_t cscale = (scale >= 160U) ? scale : 160U;
    if (caps_override) hsv_to_rgb(g_cfg.caps_hue, g_cfg.caps_sat, 255, &cap[0], &cap[1], &cap[2]);
    bool row_nonzero = false;

    for (int8_t out = 15; out >= 0; out--) {
        uint16_t w[3];
        for (uint8_t chip = 0; chip < 3; chip++) {
            uint8_t m = g_map[chip][out], led = (uint8_t)(m >> 2), c = (uint8_t)(m & 3U);
            uint16_t v = 0;
            if (g_test_on) v = (g_test[chip] >> out) & 1U ? g_test_level : 0U;
            else if (m == 0xFFU) v = 0;
            else if (caps_override && led == 1) v = (uint16_t)(cap[c] * cscale);
            else v = (uint16_t)(g_fb[next][led][c] * scale);
            if (v) row_nonzero = true;
            w[chip] = v;
        }
        /* Old row off before anything new can show */
        if (out == 0) g_rgb_rows[prev].port->BS = g_rgb_rows[prev].mask;
        sm_shift(w, (out == 0 && (g_flags & 2U)) ? 3 : 1);
    }
    if (!(g_flags & 2U)) sm_pulse_le(3);
    if (g_flags & 1U) sm_pulse_le(13);
    if (g_test_on && !((g_test_rows >> next) & 1U)) row_nonzero = false;
    /* Dark rows stay switched off, so nothing can glow on them */
    if (row_nonzero) g_rgb_rows[next].port->BR = g_rgb_rows[next].mask;

    /* Never let the lights crowd out keys and USB: slow the rows down if an update takes too long */
    uint32_t took = TIMER1->COUNT, period = TIMER1->MAT0A;
    if (((TIMER1->IF_OF & 0x10UL) || took > period / 2U) && period < 60000UL) TIMER1->MAT0A = period + 4000UL;
#ifdef LIGHT_PROBE
    g_isr_us = (uint16_t)(took / 24U);
#endif
}

/* VIA Channel 3 accessors */
void    rgb_set_brightness(uint8_t val) { g_cfg.brightness = val; }
uint8_t rgb_get_brightness(void)        { return g_cfg.brightness; }
void    rgb_set_mode(uint8_t mode) {
    if (mode >= RGB_EFFECT_COUNT || mode == g_cfg.mode) return;
    if (mode != RGB_EFFECT_OFF) g_last_mode = mode; else if (g_cfg.mode != RGB_EFFECT_OFF) g_last_mode = g_cfg.mode;
    g_cfg.mode = mode;
    for (uint8_t r = 0; r < MATRIX_ROWS; r++) for (uint8_t i = 0; i < 14; i++) g_glow[r][i] = 0;
    for (uint8_t k = 0; k < 6; k++) g_ripple[k].age = 0;
}
uint8_t rgb_get_mode(void)              { return g_cfg.mode; }
void    rgb_set_speed(uint8_t speed)    { g_cfg.speed = speed; }
uint8_t rgb_get_speed(void)             { return g_cfg.speed; }
void    rgb_set_color(uint8_t h, uint8_t s) { g_cfg.hue = h; g_cfg.sat = s; }
void    rgb_get_color(uint8_t *h, uint8_t *s) { *h = g_cfg.hue; *s = g_cfg.sat; }
void    rgb_set_caps_color(uint8_t h, uint8_t s) { g_cfg.caps_hue = h; g_cfg.caps_sat = s; }
void    rgb_get_caps_color(uint8_t *h, uint8_t *s) { *h = g_cfg.caps_hue; *s = g_cfg.caps_sat; }

void    rgb_set_color2(uint8_t h, uint8_t s) { g_cfg.hue2 = h; g_cfg.sat2 = s; }
void    rgb_get_color2(uint8_t *h, uint8_t *s) { *h = g_cfg.hue2; *s = g_cfg.sat2; }
bool rgb_get_option(uint8_t id, uint8_t *val) {
    switch (id) {
        case 7:  *val = g_cfg.reverse; return true;
        case 8:  *val = g_cfg.idle_minutes; return true;
        case 9:  *val = g_cfg.caps_style; return true;
        case 10: *val = g_cfg.show_layer; return true;
        default: return false;
    }
}
bool rgb_set_option(uint8_t id, uint8_t val) {
    switch (id) {
        case 7:  g_cfg.reverse = val != 0; return true;
        case 8:  g_cfg.idle_minutes = val; g_last_key_ms = timer_read_ms(); return true;
        case 9:  if (val < 3U) g_cfg.caps_style = val; return true;
        case 10: g_cfg.show_layer = val != 0; return true;
        default: return false;
    }
}

bool rgb_key(uint16_t kc) {
    /* order used by VIA: toggle, next, previous, hue +-, saturation +-, brightness +-, speed +- */
    uint8_t k;
    if (kc == 0x7840U) { if (g_cfg.mode == RGB_EFFECT_OFF) rgb_set_mode(g_last_mode); return true; }
    if (kc == 0x7841U) { rgb_set_mode(RGB_EFFECT_OFF); return true; }
    if (kc >= 0x7842U && kc <= 0x784CU) k = (uint8_t)(kc - 0x7842U);
    else if (kc >= 0x7820U && kc <= 0x782AU) k = (uint8_t)(kc - 0x7820U);
    else return false;
    uint8_t m = g_cfg.mode;
    switch (k) {
        case 0: rgb_set_mode(m == RGB_EFFECT_OFF ? g_last_mode : RGB_EFFECT_OFF); break;
        case 1: rgb_set_mode((uint8_t)(m + 1U >= RGB_EFFECT_COUNT ? 1U : m + 1U)); break;
        case 2: rgb_set_mode((uint8_t)(m <= 1U ? RGB_EFFECT_COUNT - 1U : m - 1U)); break;
        case 3: g_cfg.hue = (uint8_t)(g_cfg.hue + 8U); break;
        case 4: g_cfg.hue = (uint8_t)(g_cfg.hue - 8U); break;
        case 5: g_cfg.sat = add8(g_cfg.sat, 16); break;
        case 6: g_cfg.sat = sub8(g_cfg.sat, 16); break;
        case 7: g_cfg.brightness = add8(g_cfg.brightness, 16); break;
        case 8: g_cfg.brightness = sub8(g_cfg.brightness, 16); break;
        case 9: g_cfg.speed = add8(g_cfg.speed, 16); break;
        default: g_cfg.speed = sub8(g_cfg.speed, 16); break;
    }
    return true;
}

rgb_config_t *rgb_raw_config(void) {
    return &g_cfg;
}

#ifdef LIGHT_PROBE
/* Test build only. 68 status | 69 test pattern(on, rows, chip0 u16, chip1, chip2, level hi)
 * 6A map(chip, 16 bytes) | 6B options(flags, wait, settings bits u16). Nothing here is saved. */
static uint32_t g_test_ms;
bool rgb_probe_packet(uint8_t d[32]);
bool rgb_probe_packet(uint8_t d[32]) {
    if (d[0] < 0x68U || d[0] > 0x6BU) return false;
    g_test_ms = timer_read_ms();
    if (d[0] == 0x69U) {
        for (uint8_t i = 0; i < 3; i++) g_test[i] = (uint16_t)(d[3 + 2 * i] | (d[4 + 2 * i] << 8));
        g_test_level = (uint16_t)((d[9] > 128U ? 128U : d[9]) << 8);
        g_test_rows = d[2];
        g_test_on = d[1] != 0;
    } else if (d[0] == 0x6AU) {
        if (d[1] < 3U) for (uint8_t i = 0; i < 16; i++) g_map[d[1]][i] = (d[2 + i] < 64U && (d[2 + i] & 3U) != 3U) ? d[2 + i] : 0xFFU;
    } else if (d[0] == 0x6BU) {
        INT0_0_ENABLE &= ~INT0_TIMER1_BIT;
        g_flags = d[1] & 3U;
        g_wait = d[2] > WAIT_MAX ? WAIT_MAX : d[2];
        sm_configure((uint16_t)((d[3] | (d[4] << 8)) & 0x0C00U));
        INT0_0_ENABLE |= INT0_TIMER1_BIT;
    }
    d[1] = 'R'; d[2] = g_selftest; d[3] = g_wait; d[4] = g_flags;
    for (uint8_t i = 0; i < 3; i++) {
        d[5 + 2 * i] = (uint8_t)g_chip_was[i]; d[6 + 2 * i] = (uint8_t)(g_chip_was[i] >> 8);
        d[11 + 2 * i] = (uint8_t)g_chip_cfg[i]; d[12 + 2 * i] = (uint8_t)(g_chip_cfg[i] >> 8);
    }
    d[17] = (uint8_t)g_isr_us; d[18] = (uint8_t)(g_isr_us >> 8);
    return true;
}
static void rgb_test_timeout(void) { if (g_test_on && (uint32_t)(timer_read_ms() - g_test_ms) > 5000U) g_test_on = false; }
#endif
