/**
 * @file ui_emoji.c
 * @version 0.1
 * @copyright Copyright (c) 2021-2026 Tuya Inc. All Rights Reserved.
 */

#include "tal_api.h"
#include "lvgl.h"
#include "ai_ui_manage.h"
#include "app_ui.h"

/***********************************************************
************************macro define************************
***********************************************************/
#define EMMO_GIF_W           160
#define EMMO_GIF_H           80
#define GIF_EMOJI_NAME_NUM   5
#define GIF_LAST_FRAME_DELAY     300   /* 3 seconds rest on last frame */
#define GIF_FREEZE_DELAY        60000  /* 60 seconds — effectively freeze */

/***********************************************************
***********************typedef define***********************
***********************************************************/
typedef struct {
    const lv_img_dsc_t *img;
    char* name[GIF_EMOJI_NAME_NUM];
} UI_GIF_EMOJI_T;

typedef struct {
    lv_obj_t     *gif;
    lv_obj_t     *container;
    uint8_t      *patched_data;
    lv_img_dsc_t  patched_desc;
} AI_UI_EMOJI_T;

/***********************************************************
***********************variable define**********************
***********************************************************/
LV_IMG_DECLARE(happy);
LV_IMG_DECLARE(sad);
LV_IMG_DECLARE(anger);
LV_IMG_DECLARE(surprise);
LV_IMG_DECLARE(sleep);
LV_IMG_DECLARE(wakeup);
LV_IMG_DECLARE(left);
LV_IMG_DECLARE(right);
LV_IMG_DECLARE(center);
LV_IMG_DECLARE(wink);
LV_IMG_DECLARE(heart_eyes);
LV_IMG_DECLARE(rolling);
LV_IMG_DECLARE(zigzag);
LV_IMG_DECLARE(rainbow);
LV_IMG_DECLARE(blink);

static const UI_GIF_EMOJI_T cGIF_EMOTION[] = {
    {&happy,       {EMOJI_HAPPY,    NULL,           NULL,               NULL, NULL} },
    {&sad,         {EMOJI_SAD,      EMOJI_FEARFUL,  EMOJI_DISAPPOINTED, NULL, NULL} },
    {&anger,       {EMOJI_ANGRY,    EMOJI_ANNOYED,  NULL,               NULL, NULL} },
    {&surprise,    {EMOJI_SURPRISE, EMOJI_CONFUSED, NULL,               NULL, NULL} },
    {&sleep,       {EMOJI_SLEEP,    NULL,           NULL,               NULL, NULL} },
    {&wakeup,      {EMOJI_WAKEUP,   NULL,           NULL,               NULL, NULL} },
    {&left,        {EMOJI_LEFT,     NULL,           NULL,               NULL, NULL} },
    {&right,       {EMOJI_RIGHT,    NULL,           NULL,               NULL, NULL} },
    {&center,      {"center",       EMOJI_NEUTRAL,  EMOJI_THINKING,     NULL, NULL} },
    {&wink,        {EMOJI_WINK,     NULL,           NULL,               NULL, NULL} },
    {&heart_eyes,  {"heart_eyes",   EMOJI_TOUCH,    NULL,               NULL, NULL} },
    {&rolling,     {"rolling",      NULL,           NULL,               NULL, NULL} },
    {&zigzag,      {"zigzag",       NULL,           NULL,               NULL, NULL} },
    {&rainbow,     {"rainbow",      NULL,           NULL,               NULL, NULL} },
    {&blink,       {"blink",        NULL,           NULL,               NULL, NULL} },
};

static AI_UI_EMOJI_T sg_ui;

/***********************************************************
***********************function define**********************
***********************************************************/
static const lv_img_dsc_t *__ui_get_emoji_gif(char *name)
{
    for (int i = 0; i < CNTSOF(cGIF_EMOTION); i++) {
        for (int j = 0; j < GIF_EMOJI_NAME_NUM; j++) {
            if (cGIF_EMOTION[i].name[j] == NULL) {
                continue;
            }

            if (0 == strcasecmp(cGIF_EMOTION[i].name[j], name)) {
                return cGIF_EMOTION[i].img;
            }
        }
    }

    return NULL;
}

/**
 * @brief Scan GIF byte data for GCE blocks, set the last frame delay.
 *        Non-last frames keep original speed for natural animation.
 *        last_delay in hundredths of a second (e.g. 300 = 3s, 60000 = freeze).
 */
static const lv_img_dsc_t *__gif_patch_delay(const lv_img_dsc_t *src, uint16_t last_delay)
{
    uint32_t data_len = src->data_size;
    uint8_t *dst_data = tal_malloc(data_len);
    if (!dst_data) {
        PR_ERR("Failed to allocate patched GIF buffer (%u bytes)", data_len);
        return src;
    }

    memcpy(dst_data, src->data, data_len);

    /* First pass: find the last GCE block position */
    uint32_t last_gce_pos = 0;
    for (uint32_t i = 0; i + 7 < data_len; i++) {
        if (dst_data[i] == 0x21 && dst_data[i+1] == 0xF9 && dst_data[i+2] == 0x04) {
            last_gce_pos = i;
        }
    }

    /* Second pass: patch delays; last frame gets a long rest delay */
    for (uint32_t i = 0; i + 7 < data_len; i++) {
        if (dst_data[i] == 0x21 && dst_data[i+1] == 0xF9 && dst_data[i+2] == 0x04) {
            uint16_t delay;
            if (i == last_gce_pos) {
                delay = last_delay;
            } else {
                delay = dst_data[i+4] | (dst_data[i+5] << 8);
                if (delay == 0) {
                    delay = 10;  /* Undefined → 100ms */
                }
                /* Non-last frames keep original speed for natural blink */
            }
            dst_data[i+4] = delay & 0xFF;
            dst_data[i+5] = (delay >> 8) & 0xFF;
        }
    }

    sg_ui.patched_desc = *src;
    sg_ui.patched_desc.data = dst_data;

    return &sg_ui.patched_desc;
}

int __ui_emoji_init(void)
{
    sg_ui.container = lv_obj_create(lv_scr_act());
    lv_obj_set_size(sg_ui.container, EMMO_GIF_W, EMMO_GIF_H);
    lv_obj_align(sg_ui.container, LV_ALIGN_TOP_MID, 0, 20);
    lv_obj_set_style_pad_all(sg_ui.container, 0, 0);
    lv_obj_set_style_border_width(sg_ui.container, 0, 0);

    sg_ui.gif = lv_gif_create(sg_ui.container);
    lv_obj_set_size(sg_ui.gif, EMMO_GIF_W, EMMO_GIF_H);
    const lv_img_dsc_t *gif_img = __ui_get_emoji_gif(EMOJI_HAPPY);
    if (gif_img) {
        lv_gif_set_src(sg_ui.gif, __gif_patch_delay(gif_img, GIF_LAST_FRAME_DELAY));
    } else {
        PR_ERR("Failed to get initial emoji gif");
    }

    lv_obj_add_flag(sg_ui.container, LV_OBJ_FLAG_HIDDEN);

    return 0;
}

void __ui_emoji_show(void)
{
    lv_obj_clear_flag(sg_ui.container, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(sg_ui.container);
}

void __ui_emoji_hide(void)
{
    lv_obj_add_flag(sg_ui.container, LV_OBJ_FLAG_HIDDEN);
}

const lv_img_dsc_t *__ui_emoji_set_emotion(char *emotion)
{
    const lv_img_dsc_t *gif = NULL;

    gif = __ui_get_emoji_gif(emotion);
    if (NULL == gif) {
        PR_ERR("Emotion '%s' not found, defaulting to happy", emotion ? emotion : "NULL");
        gif = __ui_get_emoji_gif(EMOJI_HAPPY);
    }

    /* Free previously patched data */
    if (sg_ui.patched_data) {
        tal_free(sg_ui.patched_data);
        sg_ui.patched_data = NULL;
    }

    uint16_t last_delay = GIF_LAST_FRAME_DELAY;
    if (0 == strcasecmp(emotion, "sleep")) {
        last_delay = GIF_FREEZE_DELAY;  /* Play sleep once, freeze on last frame */
    }

    const lv_img_dsc_t *patched = __gif_patch_delay(gif, last_delay);
    sg_ui.patched_data = (uint8_t *)patched->data;

    lv_gif_set_src(sg_ui.gif, patched);

    return gif;
}
