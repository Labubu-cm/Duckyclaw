#include "../ui.h"
#include <string.h>
#include <stdio.h>
#include "tal_time_service.h"

/* ============ GLOBALS ============ */
lv_obj_t *ui_standby;
static lv_obj_t *stby_clock_h;
static lv_obj_t *stby_clock_m;
static lv_obj_t *stby_clock_colon;
static lv_obj_t *stby_date_label;
static lv_obj_t *stby_weekday_label;
static lv_obj_t *stby_temp_label;
static lv_obj_t *stby_humi_label;
static lv_obj_t *stby_weather_label;
lv_obj_t *ui_standby_wifi_icon = NULL;

/* SHT31 & weather labels (extern for cross-screen updates from ui_home.c) */
lv_obj_t *ui_standby_temp_label    = NULL;
lv_obj_t *ui_standby_humi_label    = NULL;
lv_obj_t *ui_standby_weather_img   = NULL;
static lv_timer_t *stby_tick_timer;

/* ============ GIF EMOJI (standby) ============ */
static lv_obj_t   *stby_gif_emoji      = NULL;
static lv_obj_t   *stby_gif_container  = NULL;
static lv_timer_t *stby_gif_seq_timer  = NULL;  /* idle sequence timer */
static lv_timer_t *stby_emotion_timer  = NULL;  /* gesture emotion → restore */

static int         stby_gif_seq_step   = 0;      /* 0=left,1=blink,2=right,3=blink */
static int         stby_gif_seq_cycles = 0;      /* completed cycles */
#define STBY_SEQ_CYCLES_MAX  5
#define SEQ_STEP_MS          1200   /* per-GIF step time */
#define EMOTION_RESTORE_MS   3000   /* show gesture emotion for 3s, then restart sequence */
#define SLEEP_MS             2500   /* how long sleep GIF runs before freeze */

static const void *gif_sequence[] = {
    [0] = &gif_left,
    [1] = &gif_blink,
    [2] = &gif_right,
    [3] = &gif_blink,
};

/* ============ IDLE SEQUENCE ============ */

static void stby_gif_seq_cb(lv_timer_t *timer)
{
    (void)timer;

    /* --- NORMAL SEQUENCE (left → blink → right → blink) --- */
    if (stby_gif_seq_cycles < STBY_SEQ_CYCLES_MAX) {

        stby_gif_seq_step++;
        if (stby_gif_seq_step > 3) {
            stby_gif_seq_step = 0;
            stby_gif_seq_cycles++;
        }

        if (stby_gif_seq_cycles >= STBY_SEQ_CYCLES_MAX) {
            /* All cycles done — show sleep then freeze */
            lv_gif_set_src(stby_gif_emoji, &gif_sleep);
            lv_timer_set_period(timer, SLEEP_MS);
        } else {
            lv_gif_set_src(stby_gif_emoji, gif_sequence[stby_gif_seq_step]);
            /* period stays SEQ_STEP_MS */
        }
        return;
    }

    /* --- SLEEP DONE: freeze and stop --- */
    lv_gif_pause(stby_gif_emoji);
    lv_timer_pause(timer);
}

/* --- gesture emotion → 3s then restart full sequence from the top --- */
static void stby_restore_seq_cb(lv_timer_t *t)
{
    lv_timer_del(t);
    stby_emotion_timer = NULL;
    if (!stby_gif_emoji) return;
    /* If standby has since been woken, don't start sequence */
    if (stby_gif_seq_timer == NULL) return;
    // PR_DEBUG("standby: emotion done, restarting seq");
    ui_standby_start_seq();
}

/* --- start sequence from step 0, cycle 0 --- */
void ui_standby_start_seq(void)
{
    if (!stby_gif_emoji) return;
    /* Cancel any pending restore */
    if (stby_emotion_timer) {
        lv_timer_del(stby_emotion_timer);
        stby_emotion_timer = NULL;
    }
    if (!stby_gif_seq_timer) {
        stby_gif_seq_timer = lv_timer_create(stby_gif_seq_cb, SEQ_STEP_MS, NULL);
    }
    lv_timer_resume(stby_gif_seq_timer);
    lv_timer_reset(stby_gif_seq_timer);
    lv_timer_set_period(stby_gif_seq_timer, SEQ_STEP_MS);

    stby_gif_seq_step   = 0;
    stby_gif_seq_cycles = 0;

    /* Immediately show first step */
    lv_gif_set_src(stby_gif_emoji, gif_sequence[0]);
    stby_gif_seq_step = 1;
    // PR_DEBUG("standby: seq started");
}

void standby_freeze_emotion(void)
{
    /* no-op — sequence timer handles sleep transition */
    (void)0;
}

void standby_show_emotion(const void *src)
{
    if (!stby_gif_emoji || !src) return;

    /* Pause the idle sequence */
    if (stby_gif_seq_timer) {
        lv_timer_pause(stby_gif_seq_timer);
    }
    /* Cancel any pending restore */
    if (stby_emotion_timer) {
        lv_timer_del(stby_emotion_timer);
        stby_emotion_timer = NULL;
    }

    lv_gif_set_src(stby_gif_emoji, src);
    /* lv_gif_set_src already resumes + resets + renders frame 0 */
    // PR_DEBUG("standby: gesture emotion shown");

    /* Schedule restart of full sequence after emotion plays */
    stby_emotion_timer = lv_timer_create(stby_restore_seq_cb, EMOTION_RESTORE_MS, NULL);
    lv_timer_set_repeat_count(stby_emotion_timer, 1);
}

/* Called when waking from standby — play wakeup once then transition to home */
static void stby_wakeup_done_cb(lv_timer_t *timer)
{
    lv_timer_del(timer);
    lv_screen_load_anim(ui_home, LV_SCR_LOAD_ANIM_FADE_ON, 300, 0, false);
}

void ui_standby_play_wakeup(void)
{
    if (!stby_gif_emoji) return;
    /* Kill sequence and restore timers — we're leaving standby */
    if (stby_gif_seq_timer) {
        lv_timer_del(stby_gif_seq_timer);
        stby_gif_seq_timer = NULL;
    }
    if (stby_emotion_timer) {
        lv_timer_del(stby_emotion_timer);
        stby_emotion_timer = NULL;
    }
    lv_gif_set_src(stby_gif_emoji, &gif_wakeup);
    /* lv_gif_set_src already resumes + resets + renders frame 0 */
    /* Transition to home after wakeup plays */
    lv_timer_t *wt = lv_timer_create(stby_wakeup_done_cb, 1200, NULL);
    lv_timer_set_repeat_count(wt, 1);
}

/* ============ EVENT ============ */
static void stby_tick_cb(lv_timer_t *timer)
{
    (void)timer;
    ui_standby_refresh_time();
}

static void ui_event_standby(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_SCREEN_LOADED) {
        standby_screen_loaded(e);
        stby_tick_timer = lv_timer_create(stby_tick_cb, 1000, NULL);
    }
    if (code == LV_EVENT_SCREEN_UNLOADED) {
        if (stby_tick_timer) {
            lv_timer_del(stby_tick_timer);
            stby_tick_timer = NULL;
        }
        if (stby_gif_seq_timer) {
            lv_timer_del(stby_gif_seq_timer);
            stby_gif_seq_timer = NULL;
        }
        if (stby_emotion_timer) {
            lv_timer_del(stby_emotion_timer);
            stby_emotion_timer = NULL;
        }
        standby_screen_unloaded(e);
    }
}

/* ============ BUILD ============ */
void ui_standby_screen_init(void)
{
    ui_standby = lv_obj_create(NULL);
    lv_obj_add_style(ui_standby, &style_bg, LV_PART_MAIN);
    lv_obj_set_scrollbar_mode(ui_standby, LV_SCROLLBAR_MODE_OFF);

    /* ---- Status Bar ---- */
    lv_obj_t *bar = lv_obj_create(ui_standby);
    lv_obj_remove_style_all(bar);
    lv_obj_set_width(bar, lv_pct(100));
    lv_obj_set_height(bar, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(bar, CLR_BG_PANEL, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(bar, LV_OPA_90, LV_PART_MAIN);
    lv_obj_set_style_pad_top(bar, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(bar, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_left(bar, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_right(bar, 8, LV_PART_MAIN);
    lv_obj_set_scrollbar_mode(bar, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bar, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    /* Left icon (standby indicator) */
    lv_obj_t *back = lv_label_create(bar);
    lv_label_set_text(back, LV_SYMBOL_LEFT);
    lv_obj_set_style_text_color(back, CLR_WARM_WHITE, LV_PART_MAIN);
    lv_obj_set_style_text_font(back, &lv_font_montserrat_16, LV_PART_MAIN);

    /* Title */
    lv_obj_t *title = lv_label_create(bar);
    lv_label_set_text(title, "待机");
    lv_obj_set_style_text_color(title, CLR_WARM_WHITE, LV_PART_MAIN);
    lv_obj_set_style_text_font(title, &ui_font_puhui_18_2, LV_PART_MAIN);

    /* WiFi icon (image-based, updated on connect/disconnect) */
    ui_standby_wifi_icon = lv_image_create(bar);
    lv_image_set_src(ui_standby_wifi_icon, &ui_img_image_icon_wifi_wifi_disconnect_30_png);
    lv_obj_set_width(ui_standby_wifi_icon, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_standby_wifi_icon, LV_SIZE_CONTENT);

    /* ---- GIF Emoji (animated eyes) ---- */
    stby_gif_container = lv_obj_create(ui_standby);
    lv_obj_set_size(stby_gif_container, lv_pct(100), 104);
    lv_obj_align(stby_gif_container, LV_ALIGN_TOP_MID, 0, 36);
    lv_obj_set_style_bg_opa(stby_gif_container, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(stby_gif_container, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(stby_gif_container, 0, LV_PART_MAIN);

    stby_gif_emoji = lv_gif_create(stby_gif_container);
    lv_obj_set_size(stby_gif_emoji, 200, 100);
    lv_obj_center(stby_gif_emoji);

    lv_gif_set_src(stby_gif_emoji, &gif_blink);

    /* Sequence timer created on screen load, not here */

    /* ---- Clock ---- */
    lv_obj_t *clock_row = lv_obj_create(ui_standby);
    lv_obj_set_size(clock_row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_align(clock_row, LV_ALIGN_TOP_MID, 0, 120);
    lv_obj_set_style_bg_opa(clock_row, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(clock_row, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(clock_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(clock_row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    stby_clock_h = lv_label_create(clock_row);
    lv_label_set_text(stby_clock_h, "12");
    lv_obj_set_style_text_color(stby_clock_h, CLR_WARM_WHITE, LV_PART_MAIN);
    lv_obj_set_style_text_font(stby_clock_h, &lv_font_montserrat_32, LV_PART_MAIN);

    stby_clock_colon = lv_label_create(clock_row);
    lv_label_set_text(stby_clock_colon, ":");
    lv_obj_set_style_text_color(stby_clock_colon, CLR_AMBER, LV_PART_MAIN);
    lv_obj_set_style_text_font(stby_clock_colon, &lv_font_montserrat_32, LV_PART_MAIN);

    stby_clock_m = lv_label_create(clock_row);
    lv_label_set_text(stby_clock_m, "00");
    lv_obj_set_style_text_color(stby_clock_m, CLR_WARM_WHITE, LV_PART_MAIN);
    lv_obj_set_style_text_font(stby_clock_m, &lv_font_montserrat_32, LV_PART_MAIN);

    /* ---- Date Row ---- */
    lv_obj_t *date_row = lv_obj_create(ui_standby);
    lv_obj_set_size(date_row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_align_to(date_row, clock_row, LV_ALIGN_OUT_BOTTOM_MID, 0, -16);
    lv_obj_set_style_bg_opa(date_row, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(date_row, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(date_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(date_row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    stby_date_label = lv_label_create(date_row);
    lv_label_set_text(stby_date_label, "5月31日");
    lv_obj_set_style_text_color(stby_date_label, CLR_TEXT_SEC, LV_PART_MAIN);
    lv_obj_set_style_text_font(stby_date_label, &ui_font_puhui_18_2, LV_PART_MAIN);
    lv_obj_set_style_margin_right(stby_date_label, 8, LV_PART_MAIN);

    stby_weekday_label = lv_label_create(date_row);
    lv_label_set_text(stby_weekday_label, "星期六");
    lv_obj_set_style_text_color(stby_weekday_label, CLR_TEXT_SEC, LV_PART_MAIN);
    lv_obj_set_style_text_font(stby_weekday_label, &ui_font_puhui_18_2, LV_PART_MAIN);

    /* ---- Status Chips ---- */
    const char *chip_names[] = {"天气", "温度", "湿度"};
    const char *chip_vals[]  = {"--",  "--°C", "--%"};
    lv_color_t  chip_colors[] = {CLR_AMBER, CLR_TEAL, CLR_AMBER};

    lv_obj_t *chip_row = lv_obj_create(ui_standby);
    lv_obj_set_size(chip_row, lv_pct(96), 64);
    lv_obj_align(chip_row, LV_ALIGN_BOTTOM_MID, 0, -40);
    lv_obj_set_style_bg_opa(chip_row, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(chip_row, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(chip_row, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(chip_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(chip_row, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    for (int i = 0; i < 3; i++) {
        lv_obj_t *chip = lv_obj_create(chip_row);
        lv_obj_set_size(chip, 62, 64);
        lv_obj_set_scrollbar_mode(chip, LV_SCROLLBAR_MODE_OFF);
        lv_obj_set_style_bg_color(chip, CLR_BG_CARD, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_width(chip, 0, LV_PART_MAIN);
        lv_obj_set_style_radius(chip, RADIUS_SM, LV_PART_MAIN);
        lv_obj_set_style_pad_all(chip, 0, LV_PART_MAIN);

        /* Top half — fixed 28px */
        lv_obj_t *top = lv_obj_create(chip);
        lv_obj_set_size(top, lv_pct(100), 28);
        lv_obj_set_scrollbar_mode(top, LV_SCROLLBAR_MODE_OFF);
        lv_obj_align(top, LV_ALIGN_TOP_MID, 0, 4);
        lv_obj_set_style_bg_opa(top, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(top, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(top, 0, LV_PART_MAIN);

        lv_obj_t *nm = lv_label_create(top);
        lv_label_set_text(nm, chip_names[i]);
        lv_obj_set_style_text_color(nm, CLR_TEXT_SEC, LV_PART_MAIN);
        lv_obj_set_style_text_font(nm, &ui_font_puhui_18_2, LV_PART_MAIN);
        lv_obj_align(nm, LV_ALIGN_CENTER, 0, 0);

        /* Bottom half — fixed 28px */
        lv_obj_t *bot = lv_obj_create(chip);
        lv_obj_set_size(bot, lv_pct(100), 28);
        lv_obj_set_scrollbar_mode(bot, LV_SCROLLBAR_MODE_OFF);
        lv_obj_align(bot, LV_ALIGN_BOTTOM_MID, 0, -4);
        lv_obj_set_style_bg_opa(bot, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(bot, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(bot, 0, LV_PART_MAIN);

        lv_obj_t *vl;
        if (i == 0) {
            /* Weather chip: image icon (native colors, no recolor) */
            vl = lv_image_create(bot);
            lv_image_set_src(vl, &img_sun_120);
            ui_standby_weather_img = vl;
        } else {
            vl = lv_label_create(bot);
            lv_label_set_text(vl, chip_vals[i]);
            lv_obj_set_style_text_color(vl, chip_colors[i], LV_PART_MAIN);
            lv_obj_set_style_text_font(vl, &ui_font_puhui_18_2, LV_PART_MAIN);
        }
        lv_obj_align(vl, LV_ALIGN_CENTER, 0, 0);

        if (i == 0) { stby_weather_label = vl; /* for destroy cleanup */ }
        if (i == 1) { stby_temp_label = vl; ui_standby_temp_label = vl; }
        if (i == 2) { stby_humi_label = vl; ui_standby_humi_label = vl; }
    }

    /* ---- Hint (standby info) ---- */
    lv_obj_t *hint = lv_label_create(ui_standby);
    lv_label_set_text(hint, "待机中 — 语音唤醒");
    lv_obj_set_style_text_color(hint, CLR_TEXT_SEC, LV_PART_MAIN);
    lv_obj_set_style_text_font(hint, &ui_font_puhui_18_2, LV_PART_MAIN);
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -8);

    /* Screen events */
    lv_obj_add_event_cb(ui_standby, ui_event_standby, LV_EVENT_ALL, NULL);
}

/* ============ DESTROY ============ */
void ui_standby_screen_destroy(void)
{
    if (ui_standby) lv_obj_del(ui_standby);
    ui_standby = NULL;
    stby_clock_h = NULL;
    stby_clock_m = NULL;
    stby_clock_colon = NULL;
    stby_date_label = NULL;
    stby_weekday_label = NULL;
    stby_temp_label = NULL;
    stby_humi_label = NULL;
    stby_weather_label = NULL;
    ui_standby_temp_label    = NULL;
    ui_standby_humi_label    = NULL;
    ui_standby_weather_img   = NULL;
    stby_gif_emoji = NULL;
    stby_gif_container = NULL;
    stby_gif_seq_timer = NULL;
    stby_emotion_timer = NULL;
    ui_standby_wifi_icon = NULL;
}

/* ============ CHIP UPDATE ============ */

void ui_standby_update_sensor(const char *weather, int temp, int humi)
{
    if (stby_weather_label && weather) {
        lv_label_set_text(stby_weather_label, weather);
    }
    if (stby_temp_label) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%d°C", temp);
        lv_label_set_text(stby_temp_label, buf);
    }
    if (stby_humi_label) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%d%%", humi);
        lv_label_set_text(stby_humi_label, buf);
    }
}

/* ============ TIME REFRESH ============ */
void ui_standby_refresh_time(void)
{
    if (!ui_standby) return;

    POSIX_TM_S now;
    if (tal_time_get_local_time_custom(0, &now) != OPRT_OK) {
        return;  /* time not synced yet, keep existing display */
    }

    char buf[8];

    lv_snprintf(buf, sizeof(buf), "%02d", now.tm_hour);
    lv_label_set_text(stby_clock_h, buf);

    lv_snprintf(buf, sizeof(buf), "%02d", now.tm_min);
    lv_label_set_text(stby_clock_m, buf);

    lv_snprintf(buf, sizeof(buf), "%d月%d日", now.tm_mon + 1, now.tm_mday);
    lv_label_set_text(stby_date_label, buf);

    const char *wdays[] = {"星期日","星期一","星期二","星期三","星期四","星期五","星期六"};
    lv_label_set_text(stby_weekday_label, wdays[now.tm_wday]);
}
