/* Runs the real matrix.c against a pretend K61B board: every key alone must give
 * exactly its own VIA position, nothing pressed must give nothing. */
#include <stdio.h>
#include <string.h>
#include "sim_regs.h"
#include "../firmware/src/wt59f164.h"
uint32_t sim_gpio[4][10];
static timer_t t3; static uint32_t irq_on;
#undef TIMER3
#define TIMER3 (&t3)
#undef INT0_0_ENABLE
#define INT0_0_ENABLE irq_on
static int pr = -1, pc = -1, stuck;
void delay_us(uint32_t us);
#include "../firmware/src/matrix.c"
static void board(void) {
    for (int q = 0; q < 4; q++) { gpio_port_t *g = (gpio_port_t *)sim_gpio[q]; g->OUT_DATA = (g->OUT_DATA | g->BS) & ~g->BR; g->BS = g->BR = 0; }
    /* pin names written out again on purpose, not taken from pins.h */
    static const char *C[14] = {"C0","C1","C2","C3","C4","C5","C6","C7","C8","C9","A8","C11","C12","A9"}; static const int R[5] = {6,5,4,3,2};
    static const char *has[5] = {"11111111111111","11111111111111","11111111111110","11111111111100","11110000111100"};
    uint32_t a = 0x7C;
    for (int c = 0; c < 14; c++) { gpio_port_t *g = (gpio_port_t *)sim_gpio[C[c][0]-'A']; int b; sscanf(C[c]+1, "%d", &b);
        if (!(g->OEN >> b & 1) && (g->OUT_DATA >> b & 1)) for (int r = 0; r < 5; r++) if (has[r][c] == '1' && !(r == pr && c == pc)) a &= ~(1u << R[r]); }
    if (stuck) a |= 0x7C;
    GPIOA->IN_DATA = a;
}
void delay_us(uint32_t us) { (void)us; board(); }
static void frames(int n) { while (n--) { for (int i = 0; i < COL_LINES * 2; i++) { board(); t3.IF_OF = 0x10; matrix_timer3_irq(); } matrix_scan(); } }
int main(void) {
    int bad = 0; for (int q = 0; q < 4; q++) { memset(sim_gpio[q], 0, sizeof sim_gpio[q]); sim_gpio[q][1] = 0xFFFF; }
    if (bootmagic_esc_held()) { bad++; puts("FAIL recovery without Esc"); }
    pr = pc = 0; if (!bootmagic_esc_held()) { bad++; puts("FAIL Esc does not open recovery"); }
    pr = -1; stuck = 1; if (bootmagic_esc_held()) { bad++; puts("FAIL stuck line opens recovery"); } stuck = 0;
    matrix_init(); frames(60);
    static const int line3[12][2] = {{0,0},{1,1},{2,2},{3,3},{4,4},{5,5},{6,6},{7,7},{8,8},{9,9},{10,10},{12,11}}, line4[8][2] = {{0,0},{1,1},{2,2},{5,3},{9,8},{10,9},{11,10},{12,11}};
    int n = 0;
    for (int r = 0; r < 5; r++) for (int c = 0; c < 14; c++) {
        int w = -1; if (r < 2 || (r == 2 && c < 13)) w = c;
        if (r == 3) for (int i = 0; i < 12; i++) if (line3[i][0] == c) w = line3[i][1];
        if (r == 4) for (int i = 0; i < 8; i++) if (line4[i][0] == c) w = line4[i][1];
        if (w < 0) continue;
        pr = r; pc = w; frames(4); n++;
        for (int q = 0; q < 5; q++) if (matrix_get_row(q) != (q == r ? 1u << c : 0)) { bad++; printf("FAIL key %d,%d\n", r, c); }
        pr = pc = -1; frames(4); for (int q = 0; q < 5; q++) if (matrix_get_row(q)) { bad++; printf("FAIL release %d,%d\n", r, c); }
    }
    for (int q = 0; q < 4; q++) { uint32_t out = ~sim_gpio[q][1] & 0xFFFF, ok = q == 0 ? 0x300 : q == 2 ? 0x1BFF : 0; if (out & ~ok) { bad++; puts("FAIL drives an unexpected pin"); } }
    printf(bad ? "matrix test FAILED\n" : "matrix test passed: %d keys\n", n); return bad != 0;
}
