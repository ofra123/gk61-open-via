/* The real via.c, keymap.c and macro.c on a PC: macros set the way VIA does it and then played, plus VIA's reset commands */
#include <stdio.h>
#include <string.h>
#include "wt59f164.h"
#include "keymap.h"
#include "macro.h"
#include "rgb.h"
#include "storage.h"
#include "usb.h"
void via_process_packet(uint8_t d[32]);
static uint32_t now; static uint16_t m[5]; static uint8_t rep[8]; static uint16_t cons; static int dirty, bad, rgbreset, boot; static char out[400]; static int o; static uint32_t at[400];
uint32_t timer_read_ms(void) { return now; } uint16_t matrix_get_row(uint8_t r) { return m[r]; } void reboot_to_cdboot(void) { boot++; } void storage_mark_dirty(void) { dirty++; } void storage_flush_if_dirty(void) { }
bool usb_is_configured(void) { return true; } bool usb_send_consumer(uint16_t u) { cons = u; return true; }
bool usb_send_keyboard(const uint8_t *r) { for (int i = 2; i < 8; i++) if (r[i] && !memchr(rep + 2, r[i], 6)) { static const char *lo = "abcdefghijklmnopqrstuvwxyz1234567890\n\033\b\t -=[]\\#;'`,./", *up = "ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()\n\033\b\t _+{}|~:\"~<>?"; at[o] = now; out[o++] = r[i] - 4 < 53 ? ((r[0] & 0x22) ? up : lo)[r[i] - 4] : '?'; } memcpy(rep, r, 8); return true; }
void rgb_notify_keypress(uint8_t r, uint8_t c) { (void)r; (void)c; } bool rgb_key(uint16_t k) { return k >= 0x7820 && k <= 0x784C; } void rgb_reset_defaults(void) { rgbreset++; }
#define S(n) void rgb_set_##n(uint8_t v) { (void)v; } uint8_t rgb_get_##n(void) { return 0; }
S(brightness) S(mode) S(speed)
#define T(n) void rgb_set_##n(uint8_t a, uint8_t b) { (void)a; (void)b; } void rgb_get_##n(uint8_t *a, uint8_t *b) { *a = *b = 0; }
T(color) T(caps_color) T(color2)
bool rgb_set_option(uint8_t i, uint8_t v) { (void)i; (void)v; return true; } bool rgb_get_option(uint8_t i, uint8_t *v) { (void)i; *v = 0; return true; }
#define OK(x) do { if (!(x)) { bad++; printf("FAIL line %d: %s [%.*s]\n", __LINE__, #x, o, out); } } while (0)
static void run(int ms) { while (ms--) { now++; keymap_task(false); } }
static void key(int r, int c, int on) { if (on) m[r] |= 1u << c; else m[r] &= ~(1u << c); now += 5; keymap_task(true); }
static void via(int a, int b, int c, int d, int e, int f) { uint8_t p[32] = { a, b, c, d, e, f }; via_process_packet(p); }
static void macros(const char *t, int n) { for (int i = 0; i < n; i += 28) { uint8_t p[32] = { 0x0F, i >> 8, i, n - i < 28 ? n - i : 28 }; memcpy(p + 4, t + i, p[3]); via_process_packet(p); } }
int main(void) { keymap_init(); macro_init(); int every = 1;
    static const char text[] = "Hello, World! 1+1=2 {a|b} ~?\n\0\1\2\xE0\1\1\x06\1\3\xE0\0" "x\1\4" "250|y\0"; macros(text, sizeof text);
    via(5, 0, 1, 1, 0x77, 0); via(5, 0, 1, 2, 0x77, 1); via(5, 0, 1, 3, 0x77, 2); via(5, 0, 1, 4, 0x77, 15);
    key(1, 1, 1); key(1, 1, 0); run(2000); OK(!memcmp(out, "Hello, World! 1+1=2 {a|b} ~?\n", o) && o == 29); OK(!rep[0] && !rep[2]); o = 0;
    key(1, 2, 1); key(1, 2, 0); for (int i = 0, s = 0; i < 100; i++) { run(1); if (rep[2] == 6) { s = 1; if (rep[0] != 1) every = 0; } if (i == 99 && !s) every = 0; } OK(every); OK(!rep[0] && !rep[2]); o = 0;
    key(1, 3, 1); key(1, 3, 0); run(600); OK(o == 2 && out[0] == 'x' && out[1] == 'y' && at[1] - at[0] >= 250 && at[1] - at[0] < 300); o = 0;
    key(1, 4, 1); key(1, 4, 0); run(100); OK(!o);
    /* Shift+key, tap-hold, layer switch and media keys chosen in VIA */
    via(5, 0, 1, 1, 0x02, 0x04); key(1, 1, 1); key(1, 1, 0); OK(o == 1 && out[0] == 'A'); o = 0;
    via(5, 0, 1, 1, 0x41, 0x04); key(1, 1, 1); key(1, 1, 0); run(60); OK(o == 1 && out[0] == 'a'); o = 0; key(1, 1, 1); run(300); OK(keymap_active_layers() == 2 && !o); key(1, 1, 0); OK(!keymap_active_layers());
    via(5, 0, 1, 1, 0x52, 0x61); via(5, 1, 1, 2, 0, 5); key(1, 1, 1); key(1, 1, 0); key(1, 2, 1); key(1, 2, 0); OK(o == 1 && out[0] == 'b'); key(1, 1, 1); key(1, 1, 0); o = 0;
    via(5, 0, 1, 1, 0, 0xA9); key(1, 1, 1); OK(cons == 0xE9); key(1, 1, 0); OK(!cons);
    /* Test Matrix, the way usevia.app reads it: first row in byte 2, then two bytes per row, high byte first */
    for (int r = 0; r < 5; r++) for (int c = 0; c < 14; c++) for (int from = 0; from < 5; from++) { uint8_t p[32] = { 2, 3, from }; m[r] = 1u << c; via_process_packet(p); for (int i = from; i < 5; i++) if ((p[3 + (i - from) * 2] << 8 | p[4 + (i - from) * 2]) != m[i]) bad++; if (p[2] != from) bad++; m[r] = 0; }
    { uint8_t p[32] = { 2, 3, 200 }; via_process_packet(p); OK(p[0] == 2 && p[2] == 200 && !p[3]); }
    /* resets, saved each time */
    dirty = 0; via(6, 0, 0, 0, 0, 0); OK(keymap_get_keycode(0, 1, 1) == KC_Q && keymap_get_keycode(1, 4, 1) == KC_WIN_LOCK && keymap_get_keycode(0, 4, 10) == KC_FN && dirty == 1 && macro_raw_buffer()[0] == 'H' && !rgbreset);
    via(0x10, 0, 0, 0, 0, 0); OK(!macro_raw_buffer()[0] && dirty == 2); macros("z", 2); via(5, 0, 1, 1, 0, 5); via(0x0A, 0, 0, 0, 0, 0); OK(!macro_raw_buffer()[0] && keymap_get_keycode(0, 1, 1) == KC_Q && rgbreset == 1); OK(!boot);
    printf(bad ? "via test FAILED\n" : "via test passed\n"); return bad != 0; }
