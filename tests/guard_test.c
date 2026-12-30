#include <stdio.h>
#include <string.h>
#include "../firmware/src/matrix_guard.h"
static int bad; 
#define CHECK(c) do{ if(!(c)){ printf("FAIL line %d: %s\n",__LINE__,#c); bad++; } }while(0)
static int any(uint16_t*r){int n=0;for(int i=0;i<MATRIX_ROWS;i++)n|=r[i];return n;}
int main(void){
    matrix_guard_t g; uint16_t r[MATRIX_ROWS]; int i,k;
    /* normal board: quiet boot, then every single key passes */
    matrix_guard_init(&g); for(i=0;i<40;i++){memset(r,0,sizeof r);matrix_guard_filter(&g,r);CHECK(!any(r));}
    for(i=0;i<MATRIX_ROWS;i++)for(k=0;k<MATRIX_COLS;k++){memset(r,0,sizeof r);r[i]=(uint16_t)(1u<<k);matrix_guard_filter(&g,r);CHECK(r[i]==(uint16_t)(1u<<k));}
    /* 14 keys pass, 15 are rejected */
    memset(r,0,sizeof r);r[0]=0x3FFF;matrix_guard_filter(&g,r);CHECK(r[0]==0x3FFF);
    memset(r,0,sizeof r);r[0]=0x3FFF;r[1]=1;matrix_guard_filter(&g,r);CHECK(!any(r));
    /* mismatched wiring: everything reads pressed forever, never types */
    matrix_guard_init(&g);for(i=0;i<5000;i++){for(k=0;k<MATRIX_ROWS;k++)r[k]=0x3FFF;matrix_guard_filter(&g,r);CHECK(!any(r));}
    /* a few lines stuck from power-up: silent, but other keys still work */
    matrix_guard_init(&g);for(i=0;i<500;i++){memset(r,0,sizeof r);r[2]=0x0101;matrix_guard_filter(&g,r);CHECK(!any(r));}
    memset(r,0,sizeof r);r[2]=0x0101;r[1]=4;matrix_guard_filter(&g,r);CHECK(r[1]==4&&r[2]==0);
    /* a key held while plugging in works again once released */
    memset(r,0,sizeof r);matrix_guard_filter(&g,r);memset(r,0,sizeof r);r[2]=0x0101;matrix_guard_filter(&g,r);CHECK(r[2]==0x0101);
    puts(bad?"guard tests FAILED":"guard tests passed"); return bad!=0;
}
