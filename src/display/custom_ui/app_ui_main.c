/**
 * @file app_ui_main.c
 * @brief Custom UI integrating emoji GIF, weather clock, and chat display.
 * @copyright Copyright (c) 2021-2026 Tuya Inc. All Rights Reserved.
 */
#include "tal_api.h"
#include "lvgl.h"
#include "lv_vendor.h"
#include "ai_ui_manage.h"
#include "ai_ui_icon_font.h"
#include "font_awesome_symbols.h"
#include "app_ui.h"

/***********************************************************
************************macro define************************
***********************************************************/
#define IDLE_TIMEOUT_MS         (5 * 1000)
#define NOTIFICATION_TIMEOUT_MS (3 * 1000)
#define EMOTION_DEBOUNCE_MS     1000
#define STANDBY_SEQ_INTERVAL_MS 1500
#define STANDBY_SEQ_PAIRS       5

/***********************************************************
***********************typedef define***********************
***********************************************************/
typedef enum {
    UI_MODE_CLOCK,
    UI_MODE_CONVERSATION,
} UI_MODE_E;

/***********************************************************
***********************variable define**********************
***********************************************************/
static UI_MODE_E     sg_ui_mode = UI_MODE_CLOCK;
static lv_timer_t   *sg_idle_timer = NULL;
static lv_timer_t   *sg_notification_timer = NULL;
static lv_obj_t     *sg_screen = NULL;

/* Conversation mode UI elements */
static lv_obj_t     *sg_status_bar = NULL;
static lv_obj_t     *sg_status_label = NULL;
static lv_obj_t     *sg_wifi_label = NULL;
static lv_obj_t     *sg_chat_label = NULL;
static lv_obj_t     *sg_notification_label = NULL;

/* Fonts */
static AI_UI_FONT_LIST_T sg_font = {0};

/* Stream state */
static bool sg_streaming = false;

/* Emotion debounce state */
static uint32_t sg_last_emotion_tick = 0;

/* Standby sequence: left→right (5 pairs) → sleep */
typedef enum {
    STANDBY_SEQ_IDLE,
    STANDBY_SEQ_LEFT,
    STANDBY_SEQ_RIGHT,
    STANDBY_SEQ_SLEEP,
} STANDBY_SEQ_STATE_E;

static STANDBY_SEQ_STATE_E sg_standby_seq_state = STANDBY_SEQ_IDLE;
static lv_timer_t *sg_standby_seq_timer = NULL;
static int  sg_standby_seq_count = 0;

/***********************************************************
*************************extern define**********************
***********************************************************/
extern int  __ui_emoji_init(void);
extern void __ui_emoji_show(void);
extern void __ui_emoji_hide(void);
extern const lv_img_dsc_t *__ui_emoji_set_emotion(char *emotion);

extern int  __ui_clock_init(void);
extern void __ui_clock_show(void);
extern void __ui_clock_hide(void);
extern void __ui_clock_update_weather(int weather_code, int temperature);
extern void __ui_clock_update_time(POSIX_TM_S *curr_time);
extern void __ui_clock_update_status(const char *status);
extern void __ui_clock_update_wifi(AI_UI_WIFI_STATUS_E wifi_status);

/***********************************************************
***********************function define**********************
***********************************************************/
static void __ui_font_init(void)
{
    sg_font.text       = ai_ui_get_text_font();
    sg_font.icon       = ai_ui_get_icon_font();
    sg_font.emoji      = ai_ui_get_emo_font();
    sg_font.emoji_list = ai_ui_get_emo_list();
}

static void __lvgl_init(void)
{
    lv_vendor_init(DISPLAY_NAME);
    lv_vendor_start(5, 1024 * 8);
}

/* ---- Standby Sequence ---- */

static void __standby_seq_stop(void)
{
    sg_standby_seq_state = STANDBY_SEQ_IDLE;
    sg_standby_seq_count = 0;
    if (sg_standby_seq_timer) {
        lv_timer_pause(sg_standby_seq_timer);
    }
}

static void __standby_seq_timer_cb(lv_timer_t *timer)
{
    switch (sg_standby_seq_state) {
    case STANDBY_SEQ_LEFT:
        sg_standby_seq_state = STANDBY_SEQ_RIGHT;
        __ui_emoji_set_emotion("right");
        break;
    case STANDBY_SEQ_RIGHT:
        sg_standby_seq_count++;
        if (sg_standby_seq_count >= STANDBY_SEQ_PAIRS) {
            sg_standby_seq_state = STANDBY_SEQ_SLEEP;
            __ui_emoji_set_emotion("sleep");
            lv_timer_pause(timer);
            return;
        }
        sg_standby_seq_state = STANDBY_SEQ_LEFT;
        __ui_emoji_set_emotion("left");
        break;
    default:
        break;
    }
}

static void __standby_seq_start(void)
{
    __ui_emoji_show();
    __ui_emoji_set_emotion("left");
    sg_standby_seq_state = STANDBY_SEQ_LEFT;
    sg_standby_seq_count = 0;

    if (sg_standby_seq_timer) {
        lv_timer_resume(sg_standby_seq_timer);
    } else {
        sg_standby_seq_timer = lv_timer_create(__standby_seq_timer_cb, STANDBY_SEQ_INTERVAL_MS, NULL);
    }
}

/* ---- Mode Switching ---- */

static void __switch_to_conversation_mode(void)
{
    if (sg_ui_mode == UI_MODE_CONVERSATION) {
        lv_timer_resume(sg_idle_timer);
        return;
    }

    sg_ui_mode = UI_MODE_CONVERSATION;
    __standby_seq_stop();
    __ui_clock_hide();
    lv_obj_clear_flag(sg_status_bar, LV_OBJ_FLAG_HIDDEN);
    __ui_emoji_show();
    lv_obj_clear_flag(sg_chat_label, LV_OBJ_FLAG_HIDDEN);
    lv_timer_resume(sg_idle_timer);
}

static void __switch_to_clock_mode(void)
{
    if (sg_ui_mode == UI_MODE_CLOCK) {
        return;
    }

    sg_ui_mode = UI_MODE_CLOCK;
    lv_obj_add_flag(sg_status_bar, LV_OBJ_FLAG_HIDDEN);
    __ui_emoji_hide();
    lv_obj_add_flag(sg_chat_label, LV_OBJ_FLAG_HIDDEN);
    __ui_clock_show();
    lv_timer_pause(sg_idle_timer);

    /* Start standby sequence on clock mode entry */
    __standby_seq_start();
}

/* ---- Idle Timer ---- */

static void __idle_timer_cb(lv_timer_t *timer)
{
    lv_timer_pause(timer);
    __switch_to_clock_mode();
}

static void __reset_idle_timer(void)
{
    if (sg_idle_timer) {
        lv_timer_reset(sg_idle_timer);
    }
}

/* ---- Notification Timer ---- */

static void __notification_timer_cb(lv_timer_t *timer)
{
    lv_obj_add_flag(sg_notification_label, LV_OBJ_FLAG_HIDDEN);
    sg_notification_timer = NULL;
}

/* ---- UI Element Creation ---- */

static void __status_bar_create(void)
{
    sg_status_bar = lv_obj_create(sg_screen);
    lv_obj_set_size(sg_status_bar, LV_HOR_RES, 20);
    lv_obj_align(sg_status_bar, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_style_pad_all(sg_status_bar, 0, 0);
    lv_obj_set_style_border_width(sg_status_bar, 0, 0);
    lv_obj_set_style_radius(sg_status_bar, 0, 0);
    lv_obj_set_style_bg_color(sg_status_bar, lv_color_hex(0x222222), 0);
    lv_obj_set_style_bg_opa(sg_status_bar, LV_OPA_COVER, 0);
    lv_obj_add_flag(sg_status_bar, LV_OBJ_FLAG_HIDDEN);

    sg_status_label = lv_label_create(sg_status_bar);
    lv_obj_set_style_text_font(sg_status_label, sg_font.text, 0);
    lv_obj_set_style_text_color(sg_status_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_align(sg_status_label, LV_ALIGN_LEFT_MID, 4, 0);
    lv_label_set_text(sg_status_label, "INITIALIZING");

    sg_wifi_label = lv_label_create(sg_status_bar);
    lv_obj_set_style_text_font(sg_wifi_label, sg_font.icon, 0);
    lv_obj_set_style_text_color(sg_wifi_label, lv_color_hex(0xAAAAAA), 0);
    lv_obj_align(sg_wifi_label, LV_ALIGN_RIGHT_MID, -4, 0);
    lv_label_set_text(sg_wifi_label, "");
}

static void __chat_label_create(void)
{
    sg_chat_label = lv_label_create(sg_screen);
    lv_obj_set_size(sg_chat_label, LV_HOR_RES - 8, 215);
    lv_obj_align(sg_chat_label, LV_ALIGN_TOP_MID, 0, 102);
    lv_obj_set_style_text_font(sg_chat_label, sg_font.text, 0);
    lv_obj_set_style_text_color(sg_chat_label, lv_color_hex(0xFFFFFF), 0);
    lv_label_set_long_mode(sg_chat_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_bg_color(sg_chat_label, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(sg_chat_label, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(sg_chat_label, 4, 0);
    lv_obj_add_flag(sg_chat_label, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(sg_chat_label, "");
}

static void __notification_label_create(void)
{
    sg_notification_label = lv_label_create(sg_screen);
    lv_obj_set_style_text_font(sg_notification_label, sg_font.text, 0);
    lv_obj_set_style_text_color(sg_notification_label, lv_color_hex(0xFFFF00), 0);
    lv_obj_align(sg_notification_label, LV_ALIGN_TOP_MID, 0, 22);
    lv_obj_set_style_bg_color(sg_notification_label, lv_color_hex(0x333333), 0);
    lv_obj_set_style_bg_opa(sg_notification_label, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(sg_notification_label, 4, 0);
    lv_obj_add_flag(sg_notification_label, LV_OBJ_FLAG_HIDDEN);
}

/* ---- Callback Implementations ---- */

static OPERATE_RET __ui_init(void)
{
    __lvgl_init();
    __ui_font_init();

    lv_vendor_disp_lock();

    sg_screen = lv_screen_active();
    lv_obj_set_style_bg_color(sg_screen, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(sg_screen, LV_OPA_COVER, 0);

    __ui_clock_init();
    __ui_emoji_init();
    __status_bar_create();
    __chat_label_create();
    __notification_label_create();

    __ui_clock_update_status("INITIALIZING");

    sg_idle_timer = lv_timer_create(__idle_timer_cb, IDLE_TIMEOUT_MS, NULL);
    lv_timer_pause(sg_idle_timer);

    sg_ui_mode = UI_MODE_CLOCK;
    __ui_clock_show();

    lv_vendor_disp_unlock();

    return OPRT_OK;
}

static void __ui_disp_user_msg(char *string)
{
    if (!string) return;

    lv_vendor_disp_lock();
    __switch_to_conversation_mode();
    lv_label_set_text_fmt(sg_chat_label, "You: %s", string);
    __reset_idle_timer();
    lv_vendor_disp_unlock();
}

static void __ui_disp_ai_msg(char *string)
{
    if (!string) return;

    lv_vendor_disp_lock();
    __switch_to_conversation_mode();
    lv_label_set_text_fmt(sg_chat_label, "AI: %s", string);
    __reset_idle_timer();
    lv_vendor_disp_unlock();
}

static void __ui_disp_ai_msg_stream_start(void)
{
    lv_vendor_disp_lock();
    __switch_to_conversation_mode();
    lv_label_set_text(sg_chat_label, "AI: ");
    sg_streaming = true;
    __reset_idle_timer();
    lv_vendor_disp_unlock();
}

static void __ui_disp_ai_msg_stream_data(char *string)
{
    if (!string) return;

    lv_vendor_disp_lock();
    __switch_to_conversation_mode();
    if (!sg_streaming) {
        lv_label_set_text(sg_chat_label, "AI: ");
        sg_streaming = true;
    }
    lv_label_ins_text(sg_chat_label, (uint32_t)strlen(lv_label_get_text(sg_chat_label)), string);
    __reset_idle_timer();
    lv_vendor_disp_unlock();
}

static void __ui_disp_ai_msg_stream_end(void)
{
    sg_streaming = false;
}

static void __ui_disp_system_msg(char *string)
{
    if (!string) return;

    lv_vendor_disp_lock();
    __switch_to_conversation_mode();
    lv_label_set_text_fmt(sg_chat_label, "System: %s", string);
    __reset_idle_timer();
    lv_vendor_disp_unlock();
}

static void __ui_disp_emotion(char *emotion)
{
    if (!emotion) return;

    uint32_t now = lv_tick_get();
    if ((now - sg_last_emotion_tick) < EMOTION_DEBOUNCE_MS) {
        return;
    }
    sg_last_emotion_tick = now;

    lv_vendor_disp_lock();
    __switch_to_conversation_mode();
    __ui_emoji_set_emotion(emotion);
    __reset_idle_timer();
    lv_vendor_disp_unlock();
}

static void __ui_disp_ai_mode_state(char *string)
{
    if (!string) return;

    lv_vendor_disp_lock();
    lv_label_set_text(sg_status_label, string);
    __ui_clock_update_status(string);

    if (0 == strcmp(string, LISTENING)) {
        __switch_to_conversation_mode();
        __ui_emoji_set_emotion("blink");
        __reset_idle_timer();
    } else if (0 == strcmp(string, STANDBY)) {
        __ui_emoji_show();
        __ui_emoji_set_emotion("blink");
        __standby_seq_stop();
    }

    lv_vendor_disp_unlock();
}

static void __ui_disp_notification(char *string)
{
    if (!string) return;

    lv_vendor_disp_lock();
    lv_label_set_text(sg_notification_label, string);
    lv_obj_clear_flag(sg_notification_label, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(sg_notification_label);

    if (sg_notification_timer) {
        lv_timer_reset(sg_notification_timer);
    } else {
        sg_notification_timer = lv_timer_create(__notification_timer_cb, NOTIFICATION_TIMEOUT_MS, NULL);
        lv_timer_set_repeat_count(sg_notification_timer, 1);
    }
    lv_vendor_disp_unlock();
}

static void __ui_disp_wifi_state(AI_UI_WIFI_STATUS_E wifi_status)
{
    lv_vendor_disp_lock();
    char *wifi_icon = ai_ui_get_wifi_icon(wifi_status);
    if (wifi_icon) {
        lv_label_set_text(sg_wifi_label, wifi_icon);
        __ui_clock_update_wifi(wifi_status);
    }
    lv_vendor_disp_unlock();
}

static void __ui_disp_ai_chat_mode(char *string)
{
    (void)string;
}

static void __ui_disp_other_msg(uint32_t type, uint8_t *data, int len)
{
    lv_vendor_disp_lock();

    switch (type) {
    case AI_UI_DISP_CLOCK_UPDATE_WEATHER:
        if (data && len == sizeof(UI_DISP_CLOCK_WEATHER_T)) {
            UI_DISP_CLOCK_WEATHER_T *info = (UI_DISP_CLOCK_WEATHER_T *)data;
            __ui_clock_update_weather(info->weather_code, info->temperature);
        } else {
            PR_ERR("Invalid weather update data");
        }
        break;

    case AI_UI_DISP_CLOCK_UPDATE_TIME:
        if (data && len == sizeof(UI_DISP_CLOCK_TIME_T)) {
            UI_DISP_CLOCK_TIME_T *time_info = (UI_DISP_CLOCK_TIME_T *)data;
            __ui_clock_update_time(&time_info->curr_time);
        } else {
            PR_ERR("Invalid time update data");
        }
        break;

    default:
        PR_ERR("Unknown custom display type: %d", (int)type);
        break;
    }

    lv_vendor_disp_unlock();
}

static OPERATE_RET __ui_disp_camera_start(uint16_t width, uint16_t height)
{
    (void)width; (void)height;
    return OPRT_NOT_SUPPORTED;
}

static OPERATE_RET __ui_disp_camera_flush(uint8_t *data, uint16_t width, uint16_t height)
{
    (void)data; (void)width; (void)height;
    return OPRT_NOT_SUPPORTED;
}

static OPERATE_RET __ui_disp_camera_end(void)
{
    return OPRT_NOT_SUPPORTED;
}

/* ---- Register ---- */

OPERATE_RET app_ai_ui_register(void)
{
    AI_UI_INTFS_T intfs;
    memset(&intfs, 0, sizeof(AI_UI_INTFS_T));

    intfs.disp_init                = __ui_init;
    intfs.disp_user_msg            = __ui_disp_user_msg;
    intfs.disp_ai_msg              = __ui_disp_ai_msg;
    intfs.disp_ai_msg_stream_start = __ui_disp_ai_msg_stream_start;
    intfs.disp_ai_msg_stream_data  = __ui_disp_ai_msg_stream_data;
    intfs.disp_ai_msg_stream_end   = __ui_disp_ai_msg_stream_end;
    intfs.disp_system_msg          = __ui_disp_system_msg;
    intfs.disp_emotion             = __ui_disp_emotion;
    intfs.disp_ai_mode_state       = __ui_disp_ai_mode_state;
    intfs.disp_notification        = __ui_disp_notification;
    intfs.disp_wifi_state          = __ui_disp_wifi_state;
    intfs.disp_ai_chat_mode        = __ui_disp_ai_chat_mode;
    intfs.disp_other_msg           = __ui_disp_other_msg;
    intfs.disp_camera_start        = __ui_disp_camera_start;
    intfs.disp_camera_flush        = __ui_disp_camera_flush;
    intfs.disp_camera_end          = __ui_disp_camera_end;

    return ai_ui_register(&intfs);
}
