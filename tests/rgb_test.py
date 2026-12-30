"""Runs the real rgb.c on this PC against pretend light chips and row switches.
usage: rgb_test.py <gcc> <work folder>"""
import re, subprocess, sys, pathlib
gcc, work = sys.argv[1], pathlib.Path(sys.argv[2]); root = pathlib.Path(__file__).resolve().parent.parent
src = (root / 'firmware/src/rgb.c').read_text(encoding='utf-8')
src = re.sub(r'([\w.\[\]]+(?:->|\.)?[\w.\[\]]*?)->(BS|BR) = ([^;]+);', r'sim_write(\1, \2_, \3);', src)
assert 'sim_write' in src and not re.search(r'->(BS|BR) =', src)
(work / 'rgb_sim_src.c').write_text(src, encoding='utf-8')
(work / 'rgb_test.c').write_text(r'''
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sim_regs.h"
#include "wt59f164.h"
#undef TIMER1
#undef TIMER2
#undef INT0_0_ENABLE
static timer_t t1, t2; static uint32_t int_en; uint32_t sim_gpio[4][10]; static uint32_t ms;
#define TIMER1 (&t1)
#define TIMER2 (&t2)
#define INT0_0_ENABLE int_en
enum { BS_, BR_ };
static void sim_write(gpio_port_t *g, int kind, uint32_t v);
#define gpio_config_output_pp sim_pp
#define gpio_config_output_od sim_od
static void sim_pp(gpio_port_t *p, uint32_t m, bool h) { p->OMOD &= ~m; p->OEN &= ~m; sim_write(p, h ? BS_ : BR_, m); }
static void sim_od(gpio_port_t *p, uint32_t m, bool h) { p->OMOD |= m; p->OEN &= ~m; sim_write(p, h ? BS_ : BR_, m); }
uint32_t timer_read_ms(void) { return ms; } void delay_us(uint32_t n) { (void)n; } void delay_ms(uint32_t n) { ms += n; }
uint8_t usb_get_kbd_leds(void); static uint8_t leds; uint8_t usb_get_kbd_leds(void) { return leds; } static uint8_t layers; static uint16_t held[5]; uint16_t matrix_get_row(uint8_t r) { return held[r]; }
uint8_t keymap_active_layers(void); uint8_t keymap_active_layers(void) { return layers; } static bool locked; uint8_t keymap_layer_has_key(uint8_t l, uint8_t r, uint8_t c); uint8_t keymap_layer_has_key(uint8_t l, uint8_t r, uint8_t c) { if (locked && r == 4 && c == 1) return 2; return l && r < 5 && c < 14 && ((r + c) & 1); }
#include "rgb_sim_src.c"
/* Three pretend SM16136S: 16 stored words each, commands by clocks while the latch wire is high.
 * New words show at once and the counter restarts only if the settings say so. SLOW: drop bits when clocked without waits. */
static uint64_t sr; static int le_clocks, lastclk, lastle; static uint16_t store[3][16], shown[3][16], cfg[3] = {0x0300, 0x0300, 0x0300};
static long bad, rows_seen, frames, words, restarts; static bool unlocked;
#ifdef SLOW
static bool too_fast(void) { return g_wait < SLOW; }
#else
static bool too_fast(void) { return false; }
#endif
static void fail(const char *s) { if (bad++ < 5) printf("FAIL %s\n", s); }
static int row_on(void) { int n = 0, r = -1; for (int i = 0; i < 5; i++) { gpio_port_t *g = g_led_rows[i].port; if (!(g->OEN & g_led_rows[i].mask) && !(g->OUT_DATA & g_led_rows[i].mask)) { n++; r = i; } } if (n > 1) fail("two rows on at once"); return r; }
static void push(void) { for (int c = 0; c < 3; c++) { for (int k = 15; k; k--) store[c][k] = store[c][k - 1]; store[c][0] = (uint16_t)(sr >> (16 * c)); } words++; }
static void show(void) { if (row_on() >= 0) fail("shows new colours while a row is on"); for (int c = 0; c < 3; c++) { if (!(cfg[c] & 0x0400) && row_on() < 0 && frames > 0) fail("new colours would show late"); for (int k = 0; k < 16; k++) shown[c][k] = store[c][k]; } frames++; }
static void command(int n) {
    if (n == 1) push(); else if (n == 3) { show(); }
    else if (n == 5) sr = (uint64_t)cfg[2] << 32 | (uint64_t)cfg[1] << 16 | cfg[0];
    else if (n == 15) unlocked = true;
    else if (n == 11) { if (!unlocked) fail("settings written while locked"); for (int c = 0; c < 3; c++) { cfg[c] = (uint16_t)(sr >> (16 * c)); if ((cfg[c] & 0x03F0) > 0x0300) fail("raises the light current"); } unlocked = false; }
    else if (n == 13) { if (row_on() >= 0) fail("restarts while a row is on"); restarts++; }
    else if (n) fail("unknown command"); }
static void sim_write(gpio_port_t *g, int kind, uint32_t v) {
    if (kind == BS_) g->OUT_DATA |= v; else g->OUT_DATA &= ~v;
    for (int q = 0; q < 4; q++) { gpio_port_t *p = (gpio_port_t *)sim_gpio[q]; uint32_t out = ~p->OEN & 0xFFFF, ok = q == 1 ? 0x7DA4 : 0; if (out & ~ok) fail("drives a pin that is not a light pin"); if (out & ~p->OMOD & ~(q == 1 ? 0x100u : 0)) fail("pushes a wire high"); }
    uint32_t o = GPIOB->OUT_DATA; int clk = o >> 13 & 1, le = o >> 14 & 1;
    if (clk && !lastclk) { sr = (sr << 1 | (too_fast() ? 0 : o >> 12 & 1)) & 0xFFFFFFFFFFFFull; if (le) le_clocks++; }
    if (!le && lastle) { command(le_clocks); le_clocks = 0; }
    if (sr >> 47 & 1) GPIOB->IN_DATA |= 0x8000; else GPIOB->IN_DATA &= ~0x8000u;
    lastclk = clk; lastle = le; }
/* chip 0 red, chip 1 green, chip 2 blue (seen on the keyboard); output n = light n+1 */
static uint16_t lit(int led, int col) { return led == 0 || led > 14 ? 0 : shown[col][led - 1]; }
int main(void) {
    for (int q = 0; q < 4; q++) { sim_gpio[q][1] = 0xFFFF; sim_gpio[q][4] = 0; }
    rgb_config_t zero = {0}; *rgb_raw_config() = zero; rgb_init(); if (rgb_get_mode() != RGB_EFFECT_RAINBOW_WAVE) fail("does not start with the rainbow");
#ifdef SLOW
    if (g_wait != (SLOW < 3 ? SLOW + 1 : 3)) fail("did not find the right speed");
#else
    if (g_selftest != 0 || g_wait != 0) fail("full speed not used");
#endif
    for (int c = 0; c < 3; c++) if (cfg[c] != 0x0F00 || g_chip_cfg[c] != 0x0F00 || g_chip_was[c] != 0x0300) fail("settings not written");
    srand(3); unsigned maxsum = 0;
    for (long n = 0; n < 30000; n++) {
        if (n % 400 == 0) { rgb_set_mode(rand() % RGB_EFFECT_COUNT); layers = rand() % 5 ? 0 : 2; rgb_set_option(7, rand() & 1); rgb_set_option(9, rand() % 3); rgb_set_option(10, rand() & 1); rgb_set_color2(rand(), rand()); rgb_set_brightness(rand() % 4 ? rand() % 256 : 0); rgb_set_speed(rand()); rgb_set_color(rand(), rand() % 3 ? rand() : 0); leds = rand() & 2; }
        if (n % 700 < 5) for (int k = 0; k < 9; k++) rgb_notify_keypress(rand() % 7, rand() % 16);
        ms += 2; if (n % 97 == 0) held[rand() % 5] ^= 1u << (rand() % 14); for (int k = 0; k < 6; k++) rgb_task(); t1.IF_OF = 0x10; long w0 = words, f0 = frames, r0 = restarts; rgb_timer1_irq(); int r = row_on(); bool any = false; unsigned sum = 0;
        if (words - w0 != 16 || frames - f0 != 1 || restarts - r0 != 1) fail("wrong number of words per row");
        unsigned base = g_cfg.mode ? g_cfg.brightness : 0; bool over = (layers && g_cfg.show_layer) || (g_cfg.caps_style == 1 && (leds & 2)); if (over && base < 100) base = 100;
        if (n % 400 > 40 && base != g_scale) fail("wrong brightness"); unsigned scale = g_scale * g_row_scale[g_cur_row] / 256;
        for (int led = 0; led < 16; led++) for (int c = 0; c < 3; c++) { uint32_t want = (uint32_t)g_fb[g_cur_row][led][c] * scale; sum += lit(led, c);
            if (g_cur_row == 2 && led == 1 && (leds & 2) && g_cfg.caps_style == 0) { uint8_t q[3]; hsv_to_rgb(g_cfg.caps_hue, g_cfg.caps_sat, 255, q, q + 1, q + 2); want = q[c] * (scale > 160 ? scale : 160); } if (want) any = true; if (lit(led, c) != want) fail("a light has the wrong colour"); }
        if (sum > maxsum) maxsum = sum; if (any != (r >= 0) || (r >= 0 && r != g_cur_row)) fail("wrong row on"); if (r >= 0) rows_seen |= 1 << r; }
    /* every effect must light up, move (unless it is a still one) and wait for keys if it is a key effect */
    leds = 0; layers = 0; rgb_set_option(8, 0); rgb_set_option(9, 0); for (int r = 0; r < 5; r++) held[r] = 0; rgb_set_brightness(200);
    for (int m = 0; m < RGB_EFFECT_COUNT; m++) for (int sp = 0; sp < 256; sp += 85) for (int rev = 0; rev < 2; rev++) {
        rgb_set_mode(0); rgb_set_mode(m); rgb_set_speed(sp); rgb_set_option(7, rev); rgb_set_color(0, 255); rgb_set_color2(170, 255); long lit_quiet = 0, lit_keys = 0, moved = 0; static uint8_t old[5][16][3];
        for (int f = 0; f < 1200; f++) { ms += 17; bool keys = f >= 600; if (keys && f % 40 == 0) rgb_notify_keypress(rand() % 5, rand() % 14); for (int k = 0; k < 7; k++) rgb_task();
            if (f < 200) continue; long s = 0; for (int r = 0; r < 5; r++) for (int l = 0; l < 16; l++) for (int c = 0; c < 3; c++) s += g_fb[r][l][c]; if (keys) lit_keys += s; else { lit_quiet += s; if (memcmp(old, g_fb, sizeof old)) moved++; } memcpy(old, g_fb, sizeof old); }
        bool key = m == 5 || m == 22 || (m >= 24 && m <= 27), still = m == 1 || m == 6 || m == 11 || m == 23 || m == 28;
        if (m == 0 ? (lit_quiet || lit_keys) : key ? (lit_quiet || !lit_keys) : !lit_quiet) { printf("effect %d speed %d: quiet %ld keys %ld\n", m, sp, lit_quiet, lit_keys); fail("effect lights wrongly"); }
        if (m && !key && (still ? moved > 2 : moved < (sp ? 100 : 25))) { printf("effect %d speed %d moved %ld\n", m, sp, moved); fail("effect does not move as it should"); } }
    /* a colour picked in VIA must reach the right chips: red, yellow, green, cyan, blue, magenta */
    { static const uint8_t hue[6] = { 0, 43, 85, 128, 171, 213 }, on[6] = { 1, 3, 2, 6, 4, 5 }; rgb_set_mode(1); rgb_set_brightness(255); rgb_set_option(9, 2);
      for (int k = 0; k < 6; k++) { rgb_set_color(hue[k], 255); for (int f = 0; f < 3; f++) { ms += 17; for (int j = 0; j < 7; j++) rgb_task(); } for (int j = 0; j < 5; j++) { t1.IF_OF = 0x10; rgb_timer1_irq(); } int got = 0; for (int c = 0; c < 3; c++) if (shown[c][4] > 40000) got |= 1 << c; else if (shown[c][4] > 6000) fail("a pure colour is not pure"); if (got != on[k]) { printf("hue %d lights chips %d, not %d\n", hue[k], got, on[k]); fail("red and blue mixed up"); } } rgb_set_option(9, 0); rgb_set_brightness(200); }
    /* right of Space the lights sit under Alt, Win, Ctrl, Fn = columns 9, 11, 12, 10 */
    { static const uint8_t col[4] = { 9, 11, 12, 10 }; for (int i = 0; i < 4; i++) if (key_of(4, 9 + i) != col[i] || light_of(4, col[i]) != 9 + i) fail("right-hand lights in the wrong order"); for (int r = 0; r < 4; r++) for (int i = 0; i < 14; i++) if (key_of(r, i) != i || light_of(r, i) != i) fail("a light moved"); if (key_of(4, 5) != 5 || key_of(4, 13) != 13 || light_of(4, 0) != 0) fail("bottom row lights"); }
    /* idle switch-off and wake-up */
    rgb_set_mode(1); rgb_set_option(8, 1); for (int f = 0; f < 3400; f++) { ms += 17; for (int k = 0; k < 7; k++) rgb_task(); } if (g_scale != 200) fail("idle too early"); for (int f = 0; f < 300; f++) { ms += 17; for (int k = 0; k < 7; k++) rgb_task(); } if (g_scale) fail("idle does not switch off"); rgb_notify_keypress(1, 1); for (int f = 0; f < 3; f++) { ms += 17; for (int k = 0; k < 7; k++) rgb_task(); } if (g_scale != 200) fail("a key does not wake the lights"); rgb_set_option(8, 0);
    /* Fn held: the Windows key turns red while the lock is on, else the second colour, even with the lights off */
    rgb_set_mode(0); rgb_set_option(10, 1); rgb_set_option(9, 0); rgb_set_color2(170, 255); layers = 2; for (int on = 0; on < 2; on++) { locked = on; for (int f = 0; f < 3; f++) { ms += 17; for (int k = 0; k < 7; k++) rgb_task(); } const uint8_t *p = g_fb[4][2]; if (on ? !(p[0] == 255 && !p[1] && !p[2]) : !(p[2] == 255 && !p[0])) fail("lock light"); if (g_scale < 100) fail("lock light too dim"); } layers = 0; locked = false;
    /* lighting keys */
    rgb_set_mode(4); for (int k = 0; k < 2; k++) { int b = k ? 0x7820 : 0x7842; rgb_key(b); if (rgb_get_mode()) fail("toggle off"); rgb_key(b); if (rgb_get_mode() != 4) fail("toggle on"); rgb_key(b + 1); if (rgb_get_mode() != 5) fail("next"); rgb_key(b + 2); if (rgb_get_mode() != 4) fail("previous"); rgb_set_brightness(250); rgb_key(b + 7); if (rgb_get_brightness() != 255) fail("brighter"); rgb_set_brightness(5); rgb_key(b + 8); if (rgb_get_brightness()) fail("dimmer"); }
    rgb_set_mode(28); rgb_key(0x7821); if (rgb_get_mode() != 1) fail("next wraps"); rgb_key(0x7822); if (rgb_get_mode() != 28) fail("previous wraps"); if (rgb_key(0x781F) || rgb_key(0x782B) || rgb_key(0x783F) || rgb_key(0x784D) || rgb_key(4)) fail("takes other keys");
    if (rows_seen != 31) fail("a row never lights"); if (maxsum > 42u * 65025u * 58 / 100) fail("over the power limit");
    printf("%s: %ld row updates, all 5 rows, at most %u%% of full white\n", bad ? "rgb test FAILED" : "rgb test passed", frames, maxsum / (42u * 65025u / 100)); return bad != 0; }
''', encoding='utf-8')
extra = sys.argv[3:]
r = subprocess.run([gcc, '-O2', '-fsanitize=undefined', '-fsanitize-undefined-trap-on-error', *extra, '-w', f'-I{root}/tests', f'-I{root}/firmware/src', f'-I{work}', str(work / 'rgb_test.c'), '-o', str(work / 'rgb_test.exe')])
sys.exit(r.returncode or subprocess.run([str(work / 'rgb_test.exe')]).returncode)
