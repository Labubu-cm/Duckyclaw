#include "ui.h"

/* ============ BOOT ANIMATION ============ */

#define BOOT_STAGES 4

static const char *stage_labels[BOOT_STAGES] = {
    "加载内核模块...",
    "初始化 LVGL 引擎...",
    "连接外设驱动...",
    "启动 UI 线程..."
};

static lv_obj_t     *scr_boot;
static lv_obj_t     *boot_progress;
static lv_obj_t     *boot_stage_label;
static lv_timer_t   *boot_timer;
static int           boot_stage;

/* ---- Auto-Standby Timer ---- */
static lv_timer_t   *standby_timer   = NULL;
static lv_timer_t   *standby_return_timer = NULL;
static bool          is_standby_mode = false;

#define AUTO_STANDBY_TIMEOUT_MS   15000   /* 15s idle → standby */
#define STANDBY_RETURN_TIMEOUT_MS 10000   /* 10s standby → return home */

static void boot_stage_cb(lv_timer_t *timer)
{
    int targets[BOOT_STAGES] = { 25, 50, 75, 100 };

    if (boot_stage < BOOT_STAGES) {
        lv_label_set_text(boot_stage_label, stage_labels[boot_stage]);
        lv_bar_set_value(boot_progress, targets[boot_stage], LV_ANIM_ON);
        boot_stage++;
        lv_timer_set_period(timer, 500);
    } else {
        lv_label_set_text(boot_stage_label, "就绪 OK");
        lv_bar_set_value(boot_progress, 100, LV_ANIM_ON);
        lv_timer_del(timer);
        boot_timer = NULL;

        /* Transition to home after brief pause */
        lv_timer_t *delay = lv_timer_create(NULL, 400, NULL);
        lv_timer_set_repeat_count(delay, 1);
        (void)delay;
        lv_obj_del_async(scr_boot);
        scr_boot = NULL;
        lv_screen_load(ui_home);

        /* Start auto-standby timer */
        standby_timer = lv_timer_create(ui_auto_standby_cb, AUTO_STANDBY_TIMEOUT_MS, NULL);
        lv_timer_set_repeat_count(standby_timer, 1);
    }
}

static void boot_anim_show(void)
{
    boot_stage = 0;

    scr_boot = lv_obj_create(NULL);
    lv_obj_add_style(scr_boot, &style_bg, LV_PART_MAIN);
    lv_obj_set_scrollbar_mode(scr_boot, LV_SCROLLBAR_MODE_OFF);

    /* ---- Logo ---- */
    lv_obj_t *logo = lv_label_create(scr_boot);
    lv_label_set_text(logo, "T5");
    lv_obj_set_style_text_color(logo, CLR_AMBER, LV_PART_MAIN);
    lv_obj_set_style_text_font(logo, &lv_font_montserrat_24, LV_PART_MAIN);
    lv_obj_align(logo, LV_ALIGN_TOP_MID, 0, 50);

    /* Brand title */
    lv_obj_t *brand = lv_label_create(scr_boot);
    lv_label_set_text(brand, "DNT5M AI-IoT");
    lv_obj_set_style_text_color(brand, CLR_WARM_WHITE, LV_PART_MAIN);
    lv_obj_set_style_text_font(brand, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_align_to(brand, logo, LV_ALIGN_OUT_BOTTOM_MID, 0, 12);

    /* Brand subtitle */
    lv_obj_t *sub = lv_label_create(scr_boot);
    lv_label_set_text(sub, "正点原子 x 涂鸦智能");
    lv_obj_set_style_text_color(sub, CLR_TEXT_SEC, LV_PART_MAIN);
    lv_obj_set_style_text_font(sub, &ui_font_puhui_18_2, LV_PART_MAIN);
    lv_obj_align_to(sub, brand, LV_ALIGN_OUT_BOTTOM_MID, 0, 6);

    /* Progress bar */
    boot_progress = lv_bar_create(scr_boot);
    lv_obj_set_size(boot_progress, 180, 4);
    lv_obj_align(boot_progress, LV_ALIGN_CENTER, 0, -10);
    lv_obj_set_style_bg_color(boot_progress, lv_color_hex(0x1C1C24), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(boot_progress, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(boot_progress, 2, LV_PART_MAIN);
    lv_obj_set_style_border_width(boot_progress, 0, LV_PART_MAIN);
    lv_obj_set_style_bg_color(boot_progress, CLR_AMBER, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(boot_progress, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_radius(boot_progress, 2, LV_PART_INDICATOR);
    lv_bar_set_range(boot_progress, 0, 100);
    lv_bar_set_value(boot_progress, 0, LV_ANIM_OFF);

    /* Stage label */
    boot_stage_label = lv_label_create(scr_boot);
    lv_label_set_text(boot_stage_label, "正在初始化...");
    lv_obj_set_style_text_color(boot_stage_label, CLR_TEXT_SEC, LV_PART_MAIN);
    lv_obj_set_style_text_font(boot_stage_label, &ui_font_puhui_18_2, LV_PART_MAIN);
    lv_obj_align_to(boot_stage_label, boot_progress, LV_ALIGN_OUT_BOTTOM_MID, 0, 8);

    /* Version */
    lv_obj_t *ver = lv_label_create(scr_boot);
    lv_label_set_text(ver, "TuyaOpen v2.0  LVGL 9.1");
    lv_obj_set_style_text_color(ver, CLR_TEXT_SEC, LV_PART_MAIN);
    lv_obj_set_style_text_font(ver, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_align(ver, LV_ALIGN_BOTTOM_MID, 0, -24);

    /* Load boot screen */
    lv_screen_load(scr_boot);

    /* Start stage timer */
    boot_timer = lv_timer_create(boot_stage_cb, 300, NULL);
}

/* ============ AUTO-STANDBY ============ */

void ui_auto_standby_cb(lv_timer_t *timer)
{
    (void)timer;
    if (is_standby_mode) return;

    lv_obj_t *current = lv_scr_act();
    if (current != ui_home) return;  /* only standby from home */

    standby_timer = NULL;  /* one-shot timer auto-deleted — clear dangling pointer */
    is_standby_mode = true;
    ui_standby_refresh_time();
    lv_screen_load_anim(ui_standby, LV_SCR_LOAD_ANIM_FADE_ON, 500, 0, false);

    /* Auto-return timer disabled — standby only exits on real interaction
     * (user_msg, assistant_msg, or LISTENING status). Without a touch screen,
     * auto-return creates an unwanted wake-loop. Re-enable if quick-glance
     * behavior is desired.
    standby_return_timer = lv_timer_create(ui_standby_return_cb, STANDBY_RETURN_TIMEOUT_MS, NULL);
    lv_timer_set_repeat_count(standby_return_timer, 1);
    */
}

void ui_standby_return_cb(lv_timer_t *timer)
{
    (void)timer;
    standby_return_timer = NULL;
    is_standby_mode = false;

    lv_obj_t *current = lv_scr_act();
    if (current == ui_standby) {
        lv_screen_load_anim(ui_home, LV_SCR_LOAD_ANIM_FADE_ON, 500, 0, false);
    }
}

/* Called by message/status updates to reset idle timer */
void ui_reset_idle_timer(void)
{
    if (is_standby_mode) {
        /* Wake up from standby */
        is_standby_mode = false;
        if (standby_return_timer) {
            lv_timer_del(standby_return_timer);
            standby_return_timer = NULL;
        }
        lv_obj_t *current = lv_scr_act();
        if (current == ui_standby) {
            ui_standby_play_wakeup();  /* wakeup GIF → transition to home */
        }
    }

    /* Restart auto-standby timer */
    if (standby_timer) {
        lv_timer_del(standby_timer);
    }
    standby_timer = lv_timer_create(ui_auto_standby_cb, AUTO_STANDBY_TIMEOUT_MS, NULL);
    lv_timer_set_repeat_count(standby_timer, 1);
}

/* ============ INIT ============ */

void ui_init(void)
{
    ui_styles_init();

    /* Pre-create all screens */
    ui_home_screen_init();
    ui_setting_screen_init();
    ui_standby_screen_init();

    /* Show boot animation first */
    boot_anim_show();
}

/* ============ DESTROY ============ */

void ui_destroy(void)
{
    if (boot_timer)           { lv_timer_del(boot_timer);           boot_timer           = NULL; }
    if (standby_timer)        { lv_timer_del(standby_timer);        standby_timer        = NULL; }
    if (standby_return_timer) { lv_timer_del(standby_return_timer); standby_return_timer = NULL; }
    if (scr_boot)             { lv_obj_del(scr_boot);               scr_boot             = NULL; }
    is_standby_mode = false;

    ui_home_screen_destroy();
    ui_setting_screen_destroy();
    ui_standby_screen_destroy();
}
