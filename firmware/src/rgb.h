#ifndef RGB_H
#define RGB_H

#include <stdint.h>
#include "matrix.h"

/* RGB Effects (VIA Channel 3, Value ID 2) */
enum {
    RGB_EFFECT_OFF            = 0,
    RGB_EFFECT_SOLID          = 1,
    RGB_EFFECT_BREATHING      = 2,
    RGB_EFFECT_RAINBOW_CYCLE  = 3,
    RGB_EFFECT_RAINBOW_WAVE   = 4,
    RGB_EFFECT_REACTIVE       = 5,
    RGB_EFFECT_RAINBOW_STILL,           /* 6 */
    RGB_EFFECT_RAINBOW_VERTICAL,
    RGB_EFFECT_RAINBOW_PINWHEEL,
    RGB_EFFECT_RAINBOW_CENTER,
    RGB_EFFECT_RAINBOW_BREATHING,       /* 10 */
    RGB_EFFECT_TWO_COLOR_FADE,
    RGB_EFFECT_TWO_COLOR_WAVE,
    RGB_EFFECT_TWO_COLOR_SWIRL,
    RGB_EFFECT_SCANNER,
    RGB_EFFECT_CHASE,                   /* 15 */
    RGB_EFFECT_TWINKLE,
    RGB_EFFECT_TWINKLE_RAINBOW,
    RGB_EFFECT_DIGITAL_RAIN,
    RGB_EFFECT_FIRE,
    RGB_EFFECT_OCEAN,                   /* 20 */
    RGB_EFFECT_AURORA,
    RGB_EFFECT_KEY_RAINBOW,
    RGB_EFFECT_KEY_FLASH,
    RGB_EFFECT_KEY_CROSS,
    RGB_EFFECT_KEY_RIPPLE,              /* 25 */
    RGB_EFFECT_KEY_RIPPLE_RAINBOW,
    RGB_EFFECT_KEY_HEATMAP,
    RGB_EFFECT_GAMING,
    RGB_EFFECT_COUNT,
};

typedef struct {
    uint8_t mode;
    uint8_t brightness;
    uint8_t speed;
    uint8_t hue;
    uint8_t sat;
    uint8_t caps_hue;
    uint8_t caps_sat;
    /* added in storage version 4; older saves keep the defaults for these */
    uint8_t hue2;
    uint8_t sat2;
    uint8_t reverse;        /* 1 = effects run the other way */
    uint8_t idle_minutes;   /* lights off after this long without a key; 0 = never */
    uint8_t caps_style;     /* 0 Caps key, 1 whole board, 2 none */
    uint8_t show_layer;     /* 1 = holding Fn lights only the keys that do something */
} rgb_config_t;
#define RGB_CONFIG_V3_SIZE 7U

void rgb_init(void);
void rgb_reset_defaults(void);
void rgb_task(void);
void rgb_timer1_irq(void);
void rgb_notify_keypress(uint8_t row, uint8_t col);

/* VIA Channel 3 (qmk_rgb_matrix standard IDs + Caps Lock color) */
void    rgb_set_brightness(uint8_t val);
uint8_t rgb_get_brightness(void);
void    rgb_set_mode(uint8_t mode);
uint8_t rgb_get_mode(void);
void    rgb_set_speed(uint8_t speed);
uint8_t rgb_get_speed(void);
void    rgb_set_color(uint8_t hue, uint8_t sat);
void    rgb_get_color(uint8_t *hue, uint8_t *sat);
void    rgb_set_caps_color(uint8_t hue, uint8_t sat);
void    rgb_get_caps_color(uint8_t *hue, uint8_t *sat);

/* The newer options, by VIA value id: 7 reverse, 8 idle minutes, 9 caps style, 10 show layer */
void    rgb_set_color2(uint8_t hue, uint8_t sat);
void    rgb_get_color2(uint8_t *hue, uint8_t *sat);
bool    rgb_set_option(uint8_t id, uint8_t val);
bool    rgb_get_option(uint8_t id, uint8_t *val);
/* Lighting keys (VIA codes 0x7820-0x782A and 0x7840-0x784C); false if kc is not one */
bool    rgb_key(uint16_t kc);

/* Persistence accessor */
rgb_config_t *rgb_raw_config(void);

#endif /* RGB_H */
