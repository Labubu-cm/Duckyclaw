#include "ui.h"
#include "app_ui_helper.h"

/* ============ HOME SCREEN EVENTS ============ */

void home_screen_loaded(lv_event_t *e)
{
    (void)e;
    uint8_t wifi_status = 0;
    app_ui_get_wifi_status(&wifi_status);
    ui_setting_wifi_update(wifi_status);
    app_ui_network_status_change_subscribe();
}

void home_screen_unloaded(lv_event_t *e)
{
    (void)e;
}

/* ============ SETTING SCREEN EVENTS ============ */

void setting_screen_loaded(lv_event_t *e)
{
    (void)e;

    uint8_t wifi_status = 0;
    app_ui_get_wifi_status(&wifi_status);
    ui_setting_wifi_update(wifi_status);

    uint32_t hour = 0, minute = 0;
    app_ui_get_time(&hour, &minute);
    ui_setting_time_update(hour, minute);

    uint32_t year = 0, month = 0, day = 0;
    app_ui_get_date(&year, &month, &day);
    ui_setting_date_update(year, month, day);

    uint8_t volume = app_ui_get_volume_value();
    ui_setting_volume_slider_update(volume);

    app_ui_get_date_time_loop_start();
}

void setting_screen_unloaded(lv_event_t *e)
{
    (void)e;
    app_ui_get_date_time_loop_stop();
}

/* ============ STANDBY SCREEN EVENTS ============ */

void standby_screen_loaded(lv_event_t *e)
{
    (void)e;
    uint8_t wifi_status = 0;
    app_ui_get_wifi_status(&wifi_status);
    ui_setting_wifi_update(wifi_status);
    ui_standby_refresh_time();
    ui_standby_start_seq();
}

void standby_screen_unloaded(lv_event_t *e)
{
    (void)e;
}

/* ============ VOLUME BAR ============ */

void volume_bar_value_changed(lv_event_t *e)
{
    uint8_t value = (uint8_t)lv_slider_get_value(lv_event_get_target_obj(e));
    app_ui_set_volume_value(value);
}

/* ============ BRIGHTNESS BAR (placeholder) ============ */

void brightness_bar_value_changed(lv_event_t *e)
{
    (void)e;
}

/* ============ THEME TOGGLE ============ */

void theme_button_changed(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_VALUE_CHANGED) {
        (void)code;
        /* Dark-only design — no action needed */
    }
}

/* ============ RESET BUTTON ============ */

void reset_button_callback(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    static uint32_t pressed_start = 0;

    if (LV_EVENT_PRESSED == code) {
        pressed_start = lv_tick_get();
    } else if (LV_EVENT_PRESSING == code) {
        if (lv_tick_elaps(pressed_start) > 3000) {
            app_ui_reset_device();
        }
    }
}
