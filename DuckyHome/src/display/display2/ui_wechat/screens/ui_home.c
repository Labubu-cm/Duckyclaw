#include "../ui.h"
#include "lang_config.h"
#include "tal_api.h"
#include <string.h>
#include <stdio.h>

/* Strip emoji & high-plane characters not in the Chinese font.
 * Returns the number of bytes in the filtered string (in-place). */
static size_t filter_emoji(char *str)
{
    char *src = str;
    char *dst = str;
    while (*src) {
        unsigned char c = (unsigned char)*src;
        size_t clen;
        uint32_t cp;
        /* Decode UTF-8 */
        if ((c & 0x80) == 0) {
            cp = c; clen = 1;
        } else if ((c & 0xE0) == 0xC0) {
            cp = c & 0x1F; clen = 2;
        } else if ((c & 0xF0) == 0xE0) {
            cp = c & 0x0F; clen = 3;
        } else if ((c & 0xF8) == 0xF0) {
            cp = c & 0x07; clen = 4;
        } else {
            src++;  /* skip continuation/invalid bytes */
            continue;
        }
        for (size_t i = 1; i < clen; i++)
            cp = (cp << 6) | ((unsigned char)src[i] & 0x3F);
        /* Keep only BMP characters (U+0000–U+FFFF) */
        if (cp <= 0xFFFF) {
            for (size_t i = 0; i < clen; i++)
                *dst++ = src[i];
        }
        src += clen;
    }
    *dst = '\0';
    return (size_t)(dst - str);
}

#define UI_CHAT_MSG_MAX_COUNT (20)

/* ============ GLOBAL WIDGETS ============ */
lv_obj_t *ui_home            = NULL;
lv_obj_t *ui_home_emoji      = NULL;
lv_obj_t *ui_home_status_label = NULL;
lv_obj_t *ui_home_icon       = NULL;
lv_obj_t *ui_home_chat       = NULL;

/* Internal — status bar (not exported) */
static lv_obj_t *ui_home_status_bar = NULL;

/* Streaming state — accumulate AI text into one bubble */
static lv_obj_t *sg_stream_bubble_label = NULL;
static lv_obj_t *sg_stream_bubble       = NULL;

/* ============ GIF EMOJI ============ */
static lv_obj_t   *ui_home_gif_emoji  = NULL;
static lv_obj_t   *ui_home_gif_container = NULL;
static lv_timer_t *gif_freeze_timer   = NULL;
#define GESTURE_FREEZE_MS  3000  /* ~4 loops of typical 160×80 GIF @ ~750ms/loop */

static void gif_freeze_cb(lv_timer_t *t)
{
    (void)t;
    /* Switch home GIF back to idle blink — clean transition, no mid-frame
     * pause that would cause visible stutter. */
    if (ui_home_gif_emoji) {
        lv_gif_set_src(ui_home_gif_emoji, &gif_blink);
        /* lv_gif_set_src already resumes + resets + renders frame 0 */
    }
    /* Restart standby idle sequence (had been killed by gesture). */
    extern void standby_freeze_emotion(void);
    standby_freeze_emotion();
    gif_freeze_timer = NULL;
}

/* ============ EMOTION MAPPING (text-based) ============ */
typedef struct {
    const char *emotion_str;
    const void *emotion_image_src;
} UI_HOME_EMOTION_T;

static UI_HOME_EMOTION_T sg_home_emotion_list[] = {
    { "BLINK",       &gif_blink       },
    { "NEUTRAL",     &gif_neutral     },
    { "HAPPY",       &gif_happy       },
    { "LAUGHING",    &gif_happy       },
    { "FUNNY",       &gif_wink        },
    { "SAD",         &gif_sad         },
    { "FEARFUL",     &gif_sad         },
    { "ANGRY",       &gif_anger       },
    { "ANNOYED",     &gif_anger       },
    { "LOVING",      &gif_heart_eyes  },
    { "EMBARRASSED", &gif_blink       },
    { "SURPRISE",    &gif_surprise    },
    { "SHOCKED",     &gif_surprise    },
    { "THINKING",    &gif_thinking    },
    { "WINK",        &gif_wink        },
    { "COOL",        &gif_wink        },
    { "RELAXED",     &gif_happy       },
    { "SLEEP",       &gif_sleep       },
    { "CONFUSED",    &gif_confused    },
    { "SILLY",       &gif_happy2      },
    { "DISAPPOINTED",&gif_sad         },
    { "WAKEUP",      &gif_wakeup      },
    { "CRYING",      &gif_sad         },
    { "CONFIDENT",   &gif_happy       },
    { "DELICIOUS",   &gif_heart_eyes  },
    { "KISSY",       &gif_heart_eyes  },
    { "LEFT",        &gif_left        },
    { "RIGHT",       &gif_right       },
};

/* ============ SCROLL TO BOTTOM ============ */
static void scroll_to_bottom_task(lv_timer_t *timer)
{
    lv_obj_t *parent = (lv_obj_t *)timer->user_data;
    lv_obj_update_layout(parent);
    lv_obj_scroll_to_y(parent, LV_COORD_MAX, LV_ANIM_OFF);
    lv_timer_del(timer);
}

/* ============ MESSAGE BUBBLE CREATION ============ */

static lv_obj_t *create_avatar_badge(lv_obj_t *parent, bool is_user)
{
    lv_obj_t *badge = lv_obj_create(parent);
    lv_obj_remove_style_all(badge);
    lv_obj_set_size(badge, 32, 32);
    lv_obj_set_style_radius(badge, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(badge,
                              is_user ? lv_color_hex(0x6A4518) : lv_color_hex(0x143D46),
                              LV_PART_MAIN);
    lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(badge,
                                  is_user ? lv_color_hex(0xF2B34A) : lv_color_hex(0x56D7DA),
                                  LV_PART_MAIN);
    lv_obj_set_style_border_width(badge, 1, LV_PART_MAIN);
    lv_obj_remove_flag(badge, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *avatar = lv_image_create(badge);
    lv_image_set_src(avatar, is_user ? &ui_img_image_heads_user_24_png
                                     : &ui_img_image_heads_ai_24_png);
    lv_obj_set_style_image_recolor(avatar,
                                   is_user ? lv_color_hex(0xFFD27A) : lv_color_hex(0xFFFFFF),
                                   LV_PART_MAIN);
    lv_obj_set_style_image_recolor_opa(avatar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_center(avatar);

    return badge;
}

static void create_msg_bubble(lv_obj_t *parent, const char *text, bool is_user)
{
    /* Filter high-plane characters (emoji etc.) not supported by the font */
    char filtered[512];
    if (text) {
        strncpy(filtered, text, sizeof(filtered) - 1);
        filtered[sizeof(filtered) - 1] = '\0';
        filter_emoji(filtered);
    } else {
        filtered[0] = '\0';
    }

    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_set_width(row, lv_pct(100));
    lv_obj_set_height(row, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(row, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(row, 2, LV_PART_MAIN);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    if (is_user) {
        /* User messages sit on the right; assistant messages sit on the left. */
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    } else {
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    }

    /* AI avatar (left side for AI messages) */
    if (!is_user) {
        lv_obj_t *avatar = create_avatar_badge(row, false);
        lv_obj_set_style_margin_right(avatar, 5, LV_PART_MAIN);
    }

    lv_obj_t *bubble = lv_obj_create(row);
    lv_obj_set_height(bubble, LV_SIZE_CONTENT);
    lv_obj_set_style_radius(bubble, RADIUS_SM, LV_PART_MAIN);
    lv_obj_set_style_pad_all(bubble, 8, LV_PART_MAIN);
    lv_obj_set_style_border_width(bubble, 0, LV_PART_MAIN);

    if (is_user) {
        /* Warm amber card for the user. */
        lv_obj_set_width(bubble, SCR_W - 64);
        lv_obj_set_style_bg_color(bubble, lv_color_hex(0x6A4518), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(bubble, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_color(bubble, lv_color_hex(0xD89432), LV_PART_MAIN);
        lv_obj_set_style_border_width(bubble, 1, LV_PART_MAIN);
    } else {
        /* Cool teal card for the assistant. */
        lv_obj_set_width(bubble, SCR_W - 80);
        lv_obj_set_style_bg_color(bubble, lv_color_hex(0x143D46), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(bubble, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_color(bubble, lv_color_hex(0x2E7D86), LV_PART_MAIN);
        lv_obj_set_style_border_width(bubble, 1, LV_PART_MAIN);
    }

    lv_obj_t *label = lv_label_create(bubble);
    lv_label_set_text(label, filtered);
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(label, is_user ? (SCR_W - 80) : (SCR_W - 96));
    lv_obj_set_style_text_color(label,
                                is_user ? lv_color_hex(0xFFF4DC) : lv_color_hex(0xF3FFFF),
                                LV_PART_MAIN);
    lv_obj_set_style_text_font(label, &ui_font_puhui_18_2, LV_PART_MAIN);

    /* User avatar: explicit right-aligned */
    if (is_user) {
        lv_obj_t *avatar = create_avatar_badge(row, true);
        lv_obj_set_style_margin_left(avatar, 5, LV_PART_MAIN);
    }

    /* Auto-scroll to show new content (no touch screen) */
    lv_timer_t *st = lv_timer_create(scroll_to_bottom_task, 80, parent);
    lv_timer_set_repeat_count(st, 1);
}

static void create_system_msg(lv_obj_t *parent, const char *text)
{
    char filtered[256];
    if (text) {
        strncpy(filtered, text, sizeof(filtered) - 1);
        filtered[sizeof(filtered) - 1] = '\0';
        filter_emoji(filtered);
    } else {
        filtered[0] = '\0';
    }

    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_set_width(row, lv_pct(100));
    lv_obj_set_height(row, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(row, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(row, 2, LV_PART_MAIN);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *label = lv_label_create(row);
    lv_label_set_text(label, filtered);
    lv_obj_set_style_text_color(label, CLR_TEXT_SEC, LV_PART_MAIN);
    lv_obj_set_style_text_font(label, &ui_font_puhui_18_2, LV_PART_MAIN);

    /* Auto-scroll for system messages too */
    lv_timer_t *st = lv_timer_create(scroll_to_bottom_task, 80, parent);
    lv_timer_set_repeat_count(st, 1);
}

/* ============ CHILD CREATED HANDLER ============ */
static void __ui_home_chat_child_created(lv_event_t *e)
{
    lv_event_code_t event_code = lv_event_get_code(e);
    if (event_code == LV_EVENT_CHILD_CREATED) {
        lv_obj_t *parent = lv_event_get_target_obj(e);
        lv_obj_t *new_child = (lv_obj_t *)lv_event_get_param(e);

        if (new_child && lv_obj_get_parent(new_child) == parent && parent == ui_home_chat) {
            int child_count = lv_obj_get_child_count(parent);
            if (child_count > UI_CHAT_MSG_MAX_COUNT) {
                lv_obj_del(lv_obj_get_child(parent, 0));
            }
        }
    }
}

/* ============ EVENT: HOME SCREEN ============ */
void ui_event_home(lv_event_t *e)
{
    lv_event_code_t event_code = lv_event_get_code(e);

    if (event_code == LV_EVENT_SCREEN_LOADED) {
        home_screen_loaded(e);
        lv_timer_t *t = lv_timer_create(scroll_to_bottom_task, 200, ui_home_chat);
        lv_timer_set_repeat_count(t, 1);
    }
    if (event_code == LV_EVENT_SCREEN_UNLOADED) {
        home_screen_unloaded(e);
    }
}

/* ============ BUILD: HOME SCREEN (non-touch optimized) ============ */
void ui_home_screen_init(void)
{
    ui_home = lv_obj_create(NULL);
    lv_obj_add_style(ui_home, &style_bg, LV_PART_MAIN);
    lv_obj_set_scrollbar_mode(ui_home, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(ui_home, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(ui_home, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    /* ---- Status Bar (display only, no touch) ---- */
    ui_home_status_bar = lv_obj_create(ui_home);
    lv_obj_remove_style_all(ui_home_status_bar);
    lv_obj_set_width(ui_home_status_bar, lv_pct(100));
    lv_obj_set_height(ui_home_status_bar, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(ui_home_status_bar, CLR_BG_PANEL, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(ui_home_status_bar, LV_OPA_90, LV_PART_MAIN);
    lv_obj_set_style_pad_top(ui_home_status_bar, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(ui_home_status_bar, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_left(ui_home_status_bar, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_right(ui_home_status_bar, 8, LV_PART_MAIN);
    lv_obj_set_scrollbar_mode(ui_home_status_bar, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(ui_home_status_bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(ui_home_status_bar, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    /* NOT clickable — no touch screen */

    /* Emoji label (left, used as icon placeholder in status bar) */
    ui_home_emoji = lv_label_create(ui_home_status_bar);
    lv_label_set_text(ui_home_emoji, LV_SYMBOL_HOME);
    lv_obj_set_style_text_color(ui_home_emoji, CLR_AMBER, LV_PART_MAIN);
    lv_obj_set_style_text_font(ui_home_emoji, &lv_font_montserrat_14, LV_PART_MAIN);

    /* Status label (center) */
    ui_home_status_label = lv_label_create(ui_home_status_bar);
    lv_obj_set_width(ui_home_status_label, lv_pct(55));
    lv_label_set_long_mode(ui_home_status_label, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_color(ui_home_status_label, CLR_WARM_WHITE, LV_PART_MAIN);
    lv_obj_set_style_text_font(ui_home_status_label, &ui_font_puhui_18_2, LV_PART_MAIN);
    lv_obj_set_style_text_align(ui_home_status_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_label_set_text(ui_home_status_label, INITIALIZING);

    /* WiFi icon (right, display only). Start in the disconnected style;
     * the network-status event turns it white after the link comes up. */
    ui_home_icon = lv_image_create(ui_home_status_bar);
    lv_image_set_src(ui_home_icon, &ui_img_image_icon_wifi_wifi_disconnect_30_png);
    lv_obj_set_width(ui_home_icon, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_home_icon, LV_SIZE_CONTENT);
    /* NOT clickable — no touch screen */

    /* ---- GIF Emoji (animated eyes/expression, below status bar) ---- */
    ui_home_gif_container = lv_obj_create(ui_home);
    lv_obj_set_size(ui_home_gif_container, lv_pct(100), 104);
    lv_obj_set_style_bg_opa(ui_home_gif_container, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(ui_home_gif_container, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(ui_home_gif_container, 0, LV_PART_MAIN);

    ui_home_gif_emoji = lv_gif_create(ui_home_gif_container);
    lv_obj_set_size(ui_home_gif_emoji, 200, 100);
    lv_obj_center(ui_home_gif_emoji);
    lv_gif_set_src(ui_home_gif_emoji, &gif_blink);

    /* ---- Chat Area ---- */
    ui_home_chat = lv_obj_create(ui_home);
    lv_obj_remove_style_all(ui_home_chat);
    lv_obj_set_width(ui_home_chat, lv_pct(100));
    lv_obj_set_flex_grow(ui_home_chat, 1);
    lv_obj_set_style_pad_all(ui_home_chat, 4, LV_PART_MAIN);
    lv_obj_set_flex_flow(ui_home_chat, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(ui_home_chat, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_scrollbar_mode(ui_home_chat, LV_SCROLLBAR_MODE_AUTO);

    /* ---- Events ---- */
    lv_obj_add_event_cb(ui_home_chat, __ui_home_chat_child_created, LV_EVENT_CHILD_CREATED, NULL);
    lv_obj_add_event_cb(ui_home, ui_event_home, LV_EVENT_ALL, NULL);
}

/* ============ DESTROY ============ */
void ui_home_screen_destroy(void)
{
    if (ui_home) lv_obj_del(ui_home);
    ui_home            = NULL;
    ui_home_emoji      = NULL;
    ui_home_status_label = NULL;
    ui_home_icon       = NULL;
    ui_home_chat       = NULL;
    ui_home_status_bar = NULL;
    ui_home_gif_emoji  = NULL;
    ui_home_gif_container = NULL;
}

/* ============ PUBLIC API ============ */

void ui_set_emotion(const char *emotion)
{
    if (!emotion) return;

    int img_index = 0;
    int count = sizeof(sg_home_emotion_list) / sizeof(sg_home_emotion_list[0]);
    for (int i = 0; i < count; i++) {
        if (strcmp(emotion, sg_home_emotion_list[i].emotion_str) == 0) {
            img_index = i;
            break;
        }
    }
    const void *src = sg_home_emotion_list[img_index].emotion_image_src;

    /* Show GIF on whichever screen is currently visible.
     * Home screen: always update its emoji. */
    if (ui_home_gif_emoji) {
        lv_gif_set_src(ui_home_gif_emoji, src);
        /* lv_gif_set_src already resumes + resets + renders frame 0 */
    }

    /* Standby screen: kill its animation sequence and show the gesture
     * GIF immediately.  The sequence will resume next time the standby
     * screen loads. */
    extern void standby_show_emotion(const void *src);
    standby_show_emotion(src);

    /* Freeze the GIF after a few loops so the expression doesn't repeat
     * endlessly.  Cancel any previous freeze timer first. */
    if (gif_freeze_timer) {
        lv_timer_del(gif_freeze_timer);
    }
    gif_freeze_timer = lv_timer_create(gif_freeze_cb, GESTURE_FREEZE_MS, NULL);
    lv_timer_set_repeat_count(gif_freeze_timer, 1);
}

void ui_setting_wifi_update(uint8_t connected)
{
    lv_obj_t *img_obj = NULL;
    lv_obj_t *current_screen = lv_scr_act();
    if (current_screen == ui_home) {
        img_obj = ui_home_icon;
    } else if (current_screen == ui_setting) {
        img_obj = ui_setting_icon;
    } else if (current_screen == ui_standby) {
        img_obj = ui_standby_wifi_icon;
    }
    if (!img_obj) return;

    if (connected) {
        lv_image_set_src(img_obj, &ui_img_image_icon_wifi_wifi_connect_30_png);
        /* Make the connected state unmistakable on the dark status bar. */
        lv_obj_set_style_image_recolor(img_obj, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
        lv_obj_set_style_image_recolor_opa(img_obj, LV_OPA_COVER, LV_PART_MAIN);
    } else {
        lv_image_set_src(img_obj, &ui_img_image_icon_wifi_wifi_disconnect_30_png);
        /* Preserve the original disconnected icon colors. */
        lv_obj_set_style_image_recolor_opa(img_obj, LV_OPA_TRANSP, LV_PART_MAIN);
    }
}

void ui_set_device_status(const char *status)
{
    if (!status || !ui_home_status_label) return;
    if (strcmp(status, LISTENING) == 0) {
        lv_label_set_text(ui_home_status_label, LISTENING);
        /* New conversation — close previous stream bubble */
        sg_stream_bubble_label = NULL;
        sg_stream_bubble = NULL;
        /* Blink while listening and waiting for user to speak */
        ui_set_emotion("BLINK");
        /* Listening means user interaction — wake from standby */
        ui_reset_idle_timer();
    } else if (strcmp(status, SPEAKING) == 0) {
        lv_label_set_text(ui_home_status_label, SPEAKING);
        /* Do NOT force emotion here — AI emotion event will set the
         * appropriate GIF based on conversation content (happy/sad/angry/...) */
        /* Speaking means active response — wake from standby */
        ui_reset_idle_timer();
    } else if (strcmp(status, PROVISIONING) == 0) {
        lv_label_set_text(ui_home_status_label, PROVISIONING);
        /* Device is in provisioning mode — don't start auto-standby timer */
    } else {
        lv_label_set_text(ui_home_status_label, STANDBY);
        /* Idle/default state: blink GIF */
        ui_set_emotion("BLINK");
        /* Do NOT reset idle timer for STANDBY — avoids wake loop from
         * periodic AI mode state updates reporting IDLE while in standby */
    }
}

void ui_set_user_msg(const char *msg)
{
    if (!msg || !ui_home_chat) return;
    /* End previous AI stream bubble */
    sg_stream_bubble_label = NULL;
    sg_stream_bubble = NULL;
    create_msg_bubble(ui_home_chat, msg, true);
    /* Wake up on new message */
    ui_reset_idle_timer();
}

void ui_set_assistant_msg(const char *msg)
{
    if (!msg || !ui_home_chat) return;
    /* If streaming, append to the existing bubble — no scroll during stream */
    if (sg_stream_bubble_label) {
        char filtered[512];
        strncpy(filtered, msg, sizeof(filtered) - 1);
        filtered[sizeof(filtered) - 1] = '\0';
        filter_emoji(filtered);
        lv_label_ins_text(sg_stream_bubble_label,
                          (uint32_t)strlen(lv_label_get_text(sg_stream_bubble_label)),
                          filtered);
        /* Periodic scroll during stream (no touch screen) */
        static uint32_t last_scroll = 0;
        if (lv_tick_elaps(last_scroll) > 1000) {
            lv_timer_t *st = lv_timer_create(scroll_to_bottom_task, 80, ui_home_chat);
            lv_timer_set_repeat_count(st, 1);
            last_scroll = lv_tick_get();
        }
        return;
    } else {
        create_msg_bubble(ui_home_chat, msg, false);
        /* Save reference for streaming — last child's last child is the label */
        lv_obj_t *last_row = lv_obj_get_child(ui_home_chat,
                                lv_obj_get_child_count(ui_home_chat) - 1);
        if (last_row) {
            /* For AI: [avatar][bubble[label]] → bubble is child 1 */
            lv_obj_t *bubble = lv_obj_get_child(last_row, 0);
            /* first child is avatar (moved to index 0), bubble might be at index 1 */
            if (lv_obj_get_child_count(last_row) > 1) {
                bubble = lv_obj_get_child(last_row, 1);
            }
            if (bubble) {
                sg_stream_bubble_label = lv_obj_get_child(bubble, 0);
            }
        }
    }
    /* Wake up on new message */
    ui_reset_idle_timer();
}

void ui_set_system_msg(const char *msg)
{
    if (!msg || !ui_home_chat) return;
    create_system_msg(ui_home_chat, msg);
    /* System messages are informative (WiFi status, volume changes, etc.) —
     * do NOT reset idle timer or wake from standby.
     * Only user/assistant messages represent actual interaction. */
}

/* ============ SENSOR DATA UPDATE ============ */

void ui_update_sensor_data(float temp, float humi, bool valid)
{
    /* Only update standby screen — home screen shows during conversation,
     * sensor data would clutter the chat UI. Temperature/humidity is only
     * relevant on the idle standby clock screen. */

    char buf[32];

    if (ui_standby_temp_label) {
        if (valid) {
            snprintf(buf, sizeof(buf), "%.1f°C", temp);
        } else {
            snprintf(buf, sizeof(buf), "--.-°C");
        }
        lv_label_set_text(ui_standby_temp_label, buf);
    }

    if (ui_standby_humi_label) {
        if (valid) {
            snprintf(buf, sizeof(buf), "%.1f%%", humi);
        } else {
            snprintf(buf, sizeof(buf), "--.-%%");
        }
        lv_label_set_text(ui_standby_humi_label, buf);
    }
}

/* ============ WEATHER DATA UPDATE ============ */

typedef struct {
    int              code;
    const lv_image_dsc_t *img;
} WEATHER_CODE_MAP_T;

static WEATHER_CODE_MAP_T sg_weather_map[] = {
    { 120, &img_sun_120 },             /* 晴 */
    { 146, &img_sun_120 },             /* 晴 */
    { 119, &img_cloudy_129 },          /* 大部晴 */
    { 129, &img_cloudy_129 },          /* 多云 */
    { 142, &img_cloudy_129 },          /* 多云 */
    { 132, &img_cloudy_129 },          /* 阴 */
    { 139, &img_small_rain_139 },      /* 小雨 */
    { 111, &img_small_rain_139 },      /* 小雨 */
    { 112, &img_rain_112 },            /* 雨 */
    { 118, &img_rain_112 },            /* 中雨 */
    { 141, &img_rain_112 },            /* 中雨 */
    { 101, &img_rain_112 },            /* 大雨 */
    { 107, &img_rain_112 },            /* 暴雨 */
    { 125, &img_rain_112 },            /* 大暴雨 */
    { 122, &img_rain_112 },            /* 阵雨 */
    { 108, &img_rain_112 },            /* 阵雨 */
    { 104, &img_snow_105 },            /* 小雪 */
    { 105, &img_snow_105 },            /* 中雪 */
    { 124, &img_snow_105 },            /* 大雪 */
    { 128, &img_snow_105 },            /* 小雪 */
    { 131, &img_snow_105 },            /* 中雪 */
    { 113, &img_snow_105 },            /* 雨夹雪 */
    { 110, &img_thunder_110 },         /* 雷电 */
    { 143, &img_thundershower_143 },   /* 雷阵雨 */
    { 102, &img_thundershower_143 },   /* 雷阵雨 */
    { 114, &img_windy_114 },           /* 风 */
    { 103, &img_windy_114 },           /* 沙尘 */
    { 116, &img_windy_114 },           /* 沙尘暴 */
    { 127, &img_windy_114 },           /* 冰雹 */
    { 140, &img_windy_114 },           /* 霾 */
    { 121, &img_windy_114 },           /* 雾 */
    { 106, &img_windy_114 },           /* 冻雾 */
};

void ui_update_weather_data(int weather_code)
{
    if (!ui_standby_weather_img) return;

    const lv_image_dsc_t *img = &img_sun_120;
    int count = sizeof(sg_weather_map) / sizeof(sg_weather_map[0]);
    for (int i = 0; i < count; i++) {
        if (sg_weather_map[i].code == weather_code) {
            img = sg_weather_map[i].img;
            break;
        }
    }
    lv_image_set_src(ui_standby_weather_img, img);
}
