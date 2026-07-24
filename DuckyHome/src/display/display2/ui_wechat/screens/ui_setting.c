#include "../ui.h"
#include "app_ui_helper.h"
#include "lang_config.h"
#include <string.h>
#include <stdio.h>

/* ============ GLOBAL WIDGETS ============ */
lv_obj_t *ui_setting              = NULL;
lv_obj_t *ui_setting_emoji        = NULL;
lv_obj_t *ui_setting_status_label = NULL;
lv_obj_t *ui_setting_icon         = NULL;
lv_obj_t *ui_setting_time         = NULL;
lv_obj_t *ui_setting_date         = NULL;
lv_obj_t *ui_setting_volume_slider = NULL;
lv_obj_t *ui_setting_battery = NULL;

/* ============ EVENT: SETTING SCREEN ============ */
void ui_event_setting(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_SCREEN_LOADED) {
        setting_screen_loaded(e);
    }
    if (code == LV_EVENT_SCREEN_UNLOADED) {
        setting_screen_unloaded(e);
    }
}

/* ============ BUILD: SETTING SCREEN (non-touch — display only) ============ */
void ui_setting_screen_init(void)
{
    ui_setting = lv_obj_create(NULL);
    lv_obj_add_style(ui_setting, &style_bg, LV_PART_MAIN);
    lv_obj_set_scrollbar_mode(ui_setting, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(ui_setting, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(ui_setting, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    /* ---- Status Bar ---- */
    lv_obj_t *status_bar = lv_obj_create(ui_setting);
    lv_obj_remove_style_all(status_bar);
    lv_obj_set_width(status_bar, lv_pct(100));
    lv_obj_set_height(status_bar, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(status_bar, CLR_BG_PANEL, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(status_bar, LV_OPA_90, LV_PART_MAIN);
    lv_obj_set_style_pad_top(status_bar, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(status_bar, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_left(status_bar, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_right(status_bar, 8, LV_PART_MAIN);
    lv_obj_set_scrollbar_mode(status_bar, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(status_bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(status_bar, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    /* Icon */
    ui_setting_emoji = lv_image_create(status_bar);
    lv_image_set_src(ui_setting_emoji, &ui_img_image_icon_back_32_png);
    lv_obj_set_width(ui_setting_emoji, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_setting_emoji, LV_SIZE_CONTENT);

    /* Title */
    ui_setting_status_label = lv_label_create(status_bar);
    lv_obj_set_width(ui_setting_status_label, lv_pct(50));
    lv_label_set_long_mode(ui_setting_status_label, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_label_set_text(ui_setting_status_label, "设备信息");
    lv_obj_set_style_text_color(ui_setting_status_label, CLR_WARM_WHITE, LV_PART_MAIN);
    lv_obj_set_style_text_font(ui_setting_status_label, &ui_font_puhui_18_2, LV_PART_MAIN);
    lv_obj_set_style_text_align(ui_setting_status_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);

    /* WiFi icon */
    ui_setting_icon = lv_image_create(status_bar);
    lv_image_set_src(ui_setting_icon, &ui_img_image_icon_wifi_wifi_disconnect_30_png);
    lv_obj_set_width(ui_setting_icon, LV_SIZE_CONTENT);
    lv_obj_set_height(ui_setting_icon, LV_SIZE_CONTENT);

    /* ---- Content ---- */
    lv_obj_t *content = lv_obj_create(ui_setting);
    lv_obj_remove_style_all(content);
    lv_obj_set_width(content, lv_pct(100));
    lv_obj_set_flex_grow(content, 1);
    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(content, LV_FLEX_ALIGN_SPACE_AROUND, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollbar_mode(content, LV_SCROLLBAR_MODE_OFF);

    /* ---- Clock ---- */
    ui_setting_time = lv_label_create(content);
    lv_label_set_text(ui_setting_time, "12:00");
    lv_obj_set_style_text_color(ui_setting_time, CLR_WARM_WHITE, LV_PART_MAIN);
    lv_obj_set_style_text_font(ui_setting_time, &lv_font_montserrat_24, LV_PART_MAIN);

    /* ---- Date ---- */
    ui_setting_date = lv_label_create(content);
    lv_label_set_text(ui_setting_date, "2025-01-01");
    lv_obj_set_style_text_color(ui_setting_date, CLR_TEXT_SEC, LV_PART_MAIN);
    lv_obj_set_style_text_font(ui_setting_date, &lv_font_montserrat_16, LV_PART_MAIN);

    /* ---- Battery ---- */
    ui_setting_battery = lv_label_create(content);
    lv_label_set_text(ui_setting_battery, "🔋 --%");
    lv_obj_set_style_text_color(ui_setting_battery, CLR_AMBER, LV_PART_MAIN);
    lv_obj_set_style_text_font(ui_setting_battery, &lv_font_montserrat_16, LV_PART_MAIN);

    /* ---- Version Info ---- */
    lv_obj_t *ver_label = lv_label_create(content);
    lv_label_set_text(ver_label, "DNT5M AI-IoT v1.0.1");
    lv_obj_set_style_text_color(ver_label, CLR_TEXT_SEC, LV_PART_MAIN);
    lv_obj_set_style_text_font(ver_label, &lv_font_montserrat_14, LV_PART_MAIN);

    /* ---- Event ---- */
    lv_obj_add_event_cb(ui_setting, ui_event_setting, LV_EVENT_ALL, NULL);
}

/* ============ DESTROY ============ */
void ui_setting_screen_destroy(void)
{
    if (ui_setting) lv_obj_del(ui_setting);
    ui_setting              = NULL;
    ui_setting_emoji        = NULL;
    ui_setting_status_label = NULL;
    ui_setting_icon         = NULL;
    ui_setting_time         = NULL;
    ui_setting_date         = NULL;
    ui_setting_volume_slider = NULL;
}

/* ============ PUBLIC API ============ */

void ui_setting_date_update(uint32_t year, uint32_t month, uint32_t day)
{
    if (!ui_setting_date) return;
    char buf[16];
    snprintf(buf, sizeof(buf), "%04d-%02d-%02d", year, month, day);
    lv_label_set_text(ui_setting_date, buf);
}

void ui_setting_time_update(uint32_t hour, uint32_t minute)
{
    if (!ui_setting_time) return;
    char buf[8];
    snprintf(buf, sizeof(buf), "%02d:%02d", hour, minute);
    lv_label_set_text(ui_setting_time, buf);
}

void ui_setting_volume_slider_update(uint32_t value)
{
    (void)value;
    /* Volume slider removed for non-touch display */
}

void ui_battery_update(uint8_t pct, bool charging)
{
    if (!ui_setting_battery) return;
    char buf[24];
    if (pct == 100) {
        snprintf(buf, sizeof(buf), "⚡ 已充满");
    } else if (charging) {
        snprintf(buf, sizeof(buf), "⚡ 充电中 %u%%", pct);
    } else if (pct <= 20) {
        snprintf(buf, sizeof(buf), "🪫 电量低 %u%%", pct);
    } else {
        snprintf(buf, sizeof(buf), "🔋 %u%%", pct);
    }
    lv_label_set_text(ui_setting_battery, buf);
}
