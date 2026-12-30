"""Draws the lighting effects as the real rgb.c computes them, on a picture of the keyboard.
Writes animated SVG files. usage: effects_preview.py <gcc> <work folder> <output folder>"""
import json, pathlib, re, subprocess, sys
gcc, work, out = sys.argv[1], pathlib.Path(sys.argv[2]), pathlib.Path(sys.argv[3]); root = pathlib.Path(__file__).resolve().parent.parent
work.mkdir(parents=True, exist_ok=True); out.mkdir(parents=True, exist_ok=True)
(work / 'dump.c').write_text(r'''
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <io.h>
#define BINARY() _setmode(1, 0x8000)
#else
#define BINARY()
#endif
#include "sim_regs.h"
#include "wt59f164.h"
static timer_t t1, t2, t0; static uint32_t ie, ms; uint32_t sim_gpio[4][10];
#undef TIMER1
#undef TIMER2
#undef INT0_0_ENABLE
#define TIMER1 (&t1)
#define TIMER2 (&t2)
#define INT0_0_ENABLE ie
uint32_t timer_read_ms(void) { return ms; } void delay_us(uint32_t n) { (void)n; } void delay_ms(uint32_t n) { ms += n; }
uint8_t usb_get_kbd_leds(void) { return 0; } static uint16_t held[5]; uint16_t matrix_get_row(uint8_t r) { return held[r]; }
#include "rgb.c"
uint8_t keymap_active_layers(void) { return 0; } bool keymap_layer_has_key(uint8_t l, uint8_t r, uint8_t c) { return false; }
int main(int n, char **v) { BINARY(); rgb_reset_defaults(); rgb_init(); rgb_set_brightness(255); int m = atoi(v[1]); rgb_set_mode(m); rgb_set_speed(atoi(v[2])); rgb_set_color(atoi(v[3]), 255); rgb_set_color2(atoi(v[4]), 255); srand(5);
    static const uint8_t row[] = {2,1,2,1,3,2,0,1,2,3,1,2}, col[] = {3,7,9,2,5,1,8,10,6,8,4,2}; int k = 0;
    for (int f = 0; f < 96 + 240; f++) { ms += 17; if (f % 22 == 0) { rgb_notify_keypress(row[k], col[k]); k = (k + 1) % 12; } for (int i = 0; i < 7; i++) rgb_task();
        if (f >= 240 && f % 3 == 0) for (int r = 0; r < 5; r++) for (int l = 1; l < 15; l++) for (int c = 0; c < 3; c++) putchar(g_fb[r][l][c] * g_row_scale[r] >> 8); } return 0; }
''', encoding='utf-8')
subprocess.run([gcc, '-O2', '-w', f'-I{root}/tests', f'-I{root}/firmware/src', str(work / 'dump.c'), '-o', str(work / 'dump.exe')], check=True)
J = json.load(open(root / 'firmware/via/gk61_via.json')); keys = []
for r, row in enumerate(J['layouts']['keymap']):
    x = 0; w = 1
    for k in row:
        if isinstance(k, dict): w = k.get('w', 1); continue
        keys.append((r, int(k.split(',')[1]), x, w)); x += w; w = 1
effects = {n: name for name, n in J['menus'][0]['content'][0]['content'][1]['options']}
U = 20; P = 9; N = 32; W = 15 * U + 2 * P; H = 5 * U + 2 * P
def colors(n):
    raw = subprocess.run([str(work / 'dump.exe'), str(n), '150', '85' if n == 18 else '135', '213'], capture_output=True, check=True).stdout; assert len(raw) == N * 210
    lift = lambda v: min(255, round((v / 255) ** 0.55 * 255)) if v else 0
    return {(r, c): ['#%02x%02x%02x' % tuple(max(22 + 6 * (j == 2), lift(v)) for j, v in enumerate(raw[k * 210 + (r * 14 + (6 if (r, c) == (4, 5) else c)) * 3:][:3])) for k in range(N)] for r, c, x, w in keys}
def board(n, secs=1.63):
    """One keyboard: a glowing plate per key with a dark key cap on top"""
    col = colors(n); s = [f'<rect x="1" y="1" width="{W - 2}" height="{H - 2}" rx="8" fill="#15161d" stroke="#2c2e3a"/>']
    for r, c, x, w in keys:
        v = col[r, c]; X = P + x * U; Y = P + r * U
        an = '' if len(set(v)) == 1 else f'<animate attributeName="fill" dur="{secs * (3 if n in (2, 10) else 1):.2f}s" repeatCount="indefinite" values="{";".join(v + v[:1] if n in (4,) else v)}"/>'
        s.append(f'<rect x="{X + .5:g}" y="{Y + .5:g}" width="{w * U - 1:g}" height="{U - 1}" rx="3.5" fill="{v[0]}">{an}</rect><rect x="{X + 3:g}" y="{Y + 2.5:g}" width="{w * U - 6:g}" height="{U - 6.5:g}" rx="2.5" fill="#1b1c24" fill-opacity=".78"/>')
    return ''.join(s)
def sheet(ids, cols, name):
    rows = -(-len(ids) // cols); GX = 14; GY = 30; w = cols * (W + GX) + GX; h = rows * (H + GY) + 14
    s = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" font-family="Segoe UI,Helvetica,Arial,sans-serif"><rect width="{w}" height="{h}" rx="12" fill="#0d0e13"/>']
    for j, n in enumerate(ids):
        x = GX + j % cols * (W + GX); y = 26 + j // cols * (H + GY)
        s.append(f'<text x="{x + W / 2:g}" y="{y - 7}" text-anchor="middle" font-size="13" fill="#d8dbe6">{effects[n]}</text><g transform="translate({x} {y})">{board(n)}</g>')
    (out / name).write_text(''.join(s) + '</svg>', encoding='utf-8')
ids = [n for n in effects if n]; third = -(-len(ids) // 3)
for k in range(3): sheet(ids[k * third:(k + 1) * third], 2, f'effects-{k + 1}.svg')
w = 760; h = 330; k = 1.9
(out / 'banner.svg').write_text(f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" font-family="Segoe UI,Helvetica,Arial,sans-serif"><rect width="{w}" height="{h}" rx="14" fill="#0d0e13"/><text x="{w / 2}" y="46" text-anchor="middle" font-size="30" font-weight="700" fill="#f2f3f8">GK61 Open VIA</text><text x="{w / 2}" y="70" text-anchor="middle" font-size="14" fill="#a3a8ba">Remap keys and control per-key RGB from your browser</text><g transform="translate({(w - W * k) / 2:g} 86) scale({k})">{board(4)}</g></svg>', encoding='utf-8')
print({p.name: p.stat().st_size // 1024 for p in out.iterdir()})
