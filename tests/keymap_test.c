/* Fn, the lighting keys, the Windows key lock and "which keys do something on Fn", run on a PC */
#include <stdio.h>
#include <string.h>
#include "wt59f164.h"
#include "keymap.h"
#include "macro.h"
#include "rgb.h"
#include "storage.h"
#include "usb.h"
static uint32_t now; static uint16_t m[5]; static uint8_t rep[8]; static uint16_t rk; static int dirty, bad;
uint32_t timer_read_ms(void) { return now; } uint16_t matrix_get_row(uint8_t r) { return m[r]; } void reboot_to_cdboot(void) { for (;;) { } }
bool usb_is_configured(void) { return true; } bool usb_send_keyboard(const uint8_t *r) { memcpy(rep, r, 8); return true; } bool usb_send_consumer(uint16_t u) { (void)u; return true; }
void rgb_notify_keypress(uint8_t r, uint8_t c) { (void)r; (void)c; } bool rgb_key(uint16_t kc) { if (kc < 0x7820 || kc > 0x784C) return false; rk = kc; return true; } void storage_mark_dirty(void) { dirty++; }
void macro_trigger(uint8_t i) { (void)i; } bool macro_task(uint32_t t) { (void)t; return false; } void macro_apply_to_report(uint8_t *a, uint8_t b[6], uint8_t *c) { (void)a; (void)b; (void)c; }
static void key(int r, int c, int on) { if (on) m[r] |= 1u << c; else m[r] &= ~(1u << c); now += 5; keymap_task(true); }
#define OK(x) do { if (!(x)) { bad++; printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)
int main(void) { keymap_init();
    key(1, 1, 1); OK(rep[2] == KC_Q); key(1, 1, 0); OK(rep[2] == 0);
    OK(!keymap_active_layers()); key(4, 10, 1); OK(keymap_active_layers() == 2); OK(keymap_layer_has_key(2, 0, 1) && !keymap_layer_has_key(2, 1, 1) && keymap_layer_has_key(2, 4, 9) && !keymap_layer_has_key(2, 4, 10));
    static const uint16_t want[6] = { 0x7820, 0x7821, 0x7823, 0x7828, 0x7827, 0x7829 }; for (int c = 1; c <= 6; c++) { dirty = 0; rk = 0; key(3, c, 1); OK(rk == want[c - 1] && dirty == 1 && rep[2] == 0); key(3, c, 0); }
    key(0, 1, 1); OK(rep[2] == KC_F1); key(0, 1, 0); key(4, 10, 0); OK(!keymap_active_layers());
    key(3, 1, 1); OK(rep[2] == KC_Z); key(3, 1, 0);
    key(4, 1, 1); OK(rep[0] == 0x08); key(4, 1, 0); keymap_set_win_lock(true); key(4, 1, 1); key(4, 0, 1); OK(rep[0] == 0x01); key(4, 1, 0); key(4, 0, 0); key(4, 11, 1); OK(rep[0] == 0); key(4, 11, 0); keymap_set_win_lock(false); key(4, 11, 1); OK(rep[0] == 0x80); key(4, 11, 0);
    printf(bad ? "keymap test FAILED\n" : "keymap test passed\n"); return bad != 0; }
