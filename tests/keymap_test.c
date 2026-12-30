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
    /* Fn + left Windows locks and unlocks, never types Windows, and is saved */
    for (int on = 1; on >= 0; on--) { dirty = 0; key(4, 10, 1); key(4, 1, 1); OK(rep[0] == 0 && dirty == 1 && keymap_get_win_lock() == on); OK(keymap_layer_has_key(2, 4, 1) == 1 + on); key(4, 1, 0); key(4, 10, 0);
        key(4, 1, 1); OK(rep[0] == (on ? 0 : 0x08)); key(4, 1, 0); key(4, 11, 1); OK(rep[0] == (on ? 0 : 0x80)); key(4, 11, 0); }
    /* let go in the other order: still nothing typed, nothing stuck */
    key(4, 10, 1); key(4, 1, 1); key(4, 10, 0); OK(rep[0] == 0); key(4, 1, 0); OK(rep[0] == 0 && keymap_get_win_lock()); keymap_set_win_lock(false);
    /* the four keys right of Space, alone and with Fn */
    static const uint8_t mod[4] = { 0x40, 0, 0x80, 0x10 }; static const uint16_t arrow[4] = { KC_LEFT, 0, KC_DOWN, KC_RGHT };
    for (int i = 0; i < 4; i++) { if (i == 1) continue; key(4, 9 + i, 1); OK(rep[0] == mod[i] && !rep[2]); key(4, 9 + i, 0); key(4, 10, 1); key(4, 9 + i, 1); OK(rep[0] == 0 && rep[2] == arrow[i]); key(4, 9 + i, 0); key(4, 10, 0); OK(!rep[0] && !rep[2]); }
    /* the key VIA calls Fn is the default, MO(1) does the same, and two of them do not get in each other's way */
    OK(keymap_get_keycode(0, 4, 10) == KC_FN); keymap_set_keycode(0, 4, 12, MO(1)); key(4, 12, 1); OK(keymap_active_layers() == 2 && !rep[0]); key(4, 10, 1); key(4, 12, 0); OK(keymap_active_layers() == 2); key(0, 1, 1); OK(rep[2] == KC_F1); key(0, 1, 0); key(4, 10, 0); OK(!keymap_active_layers());
    /* VIA's "Fn1 (Fn3)" and "Fn2 (Fn3)" */
    keymap_set_keycode(0, 4, 12, 0x7C77); keymap_set_keycode(0, 4, 2, 0x7C78); keymap_set_keycode(2, 1, 1, KC_A); keymap_set_keycode(3, 1, 1, KC_C);
    key(4, 12, 1); OK(keymap_active_layers() == 2); key(0, 1, 1); OK(rep[2] == KC_F1); key(0, 1, 0); key(4, 2, 1); OK(keymap_active_layers() == 0x0E); key(1, 1, 1); OK(rep[2] == KC_C); key(1, 1, 0);
    key(4, 12, 0); OK(keymap_active_layers() == 4); key(1, 1, 1); OK(rep[2] == KC_A); key(1, 1, 0); key(4, 2, 0); OK(!keymap_active_layers()); key(1, 1, 1); OK(rep[2] == KC_Q); key(1, 1, 0);
    printf(bad ? "keymap test FAILED\n" : "keymap test passed\n"); return bad != 0; }
