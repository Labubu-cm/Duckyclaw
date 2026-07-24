#ifndef UI_STYLES_H
#define UI_STYLES_H

#include "lvgl/lvgl.h"

/* ============ DESIGN TOKENS (lvgl_app palette) ============ */

/* Colors — warm amber on deep charcoal */
#define CLR_BG_DEEP        lv_color_hex(0x0B0B0F)
#define CLR_BG_PANEL       lv_color_hex(0x141419)
#define CLR_BG_CARD        lv_color_hex(0x1C1C24)
#define CLR_AMBER          lv_color_hex(0xF0A040)
#define CLR_AMBER_DIM      lv_color_hex(0xC07828)
#define CLR_TEAL           lv_color_hex(0x4DB8B0)
#define CLR_WARM_WHITE     lv_color_hex(0xE8E0D8)
#define CLR_WARM_WHITE_DIM lv_color_hex(0x9A9490)
#define CLR_TEXT_SEC       lv_color_hex(0x7A7570)
#define CLR_RED_SOFT       lv_color_hex(0xDA424A)

/* Opacities */
#define OPA_SUBTLE         15
#define OPA_CARD           8

/* Dimensions — 240x320 SPI LCD */
#define SCR_W              240
#define SCR_H              320
#define RADIUS_SM          6
#define RADIUS_MD          12
#define RADIUS_LG          18

/* Animation durations (ms) */
#define ANIM_TRANSITION    300

/* ============ SHARED STYLES ============ */
extern lv_style_t style_bg;
extern lv_style_t style_card;
extern lv_style_t style_status_bar;
extern lv_style_t style_title;
extern lv_style_t style_body;
extern lv_style_t style_caption;

void ui_styles_init(void);

#endif
