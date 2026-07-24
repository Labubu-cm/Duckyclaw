#ifndef _YOUR_CHAT_BOT_WECHAT_UI_H
#define _YOUR_CHAT_BOT_WECHAT_UI_H

#ifdef __cplusplus
extern "C" {
#endif

#include "lvgl/lvgl.h"
#include "ui_styles.h"
#include <stdbool.h>

/* ============ UI INIT / DESTROY ============ */
void ui_init(void);
void ui_destroy(void);

/* ============ SCREENS ============ */
extern lv_obj_t *ui_home;
extern lv_obj_t *ui_setting;
extern lv_obj_t *ui_standby;

/* ============ HOME SCREEN WIDGETS ============ */
extern lv_obj_t *ui_home_emoji;
extern lv_obj_t *ui_home_status_label;
extern lv_obj_t *ui_home_icon;
extern lv_obj_t *ui_home_chat;

/* ============ SETTING SCREEN WIDGETS ============ */
extern lv_obj_t *ui_setting_emoji;
extern lv_obj_t *ui_setting_icon;
extern lv_obj_t *ui_setting_time;
extern lv_obj_t *ui_setting_date;
extern lv_obj_t *ui_setting_volume_slider;

/* ============ HOME SCREEN API ============ */
void ui_home_screen_init(void);
void ui_home_screen_destroy(void);
void ui_set_emotion(const char *emotion);
void ui_setting_wifi_update(uint8_t connected);
void ui_set_device_status(const char *status);
void ui_set_user_msg(const char *msg);
void ui_set_assistant_msg(const char *msg);
void ui_set_system_msg(const char *msg);

/* ============ SETTING SCREEN API ============ */
void ui_setting_screen_init(void);
void ui_setting_screen_destroy(void);
void ui_setting_date_update(uint32_t year, uint32_t month, uint32_t day);
void ui_setting_time_update(uint32_t hour, uint32_t minute);
void ui_setting_volume_slider_update(uint32_t value);

/* ============ STANDBY SCREEN API ============ */
void ui_standby_screen_init(void);
void ui_standby_screen_destroy(void);
void ui_standby_refresh_time(void);
void ui_standby_start_seq(void);
void ui_standby_play_wakeup(void);
extern lv_obj_t *ui_standby_wifi_icon;

/* ============ SENSOR DATA API ============ */
void ui_update_sensor_data(float temp, float humi, bool valid);
void ui_update_weather_data(int weather_code);

/* ============ BATTERY API ============ */
void ui_battery_update(uint8_t pct, bool charging);
extern lv_obj_t *ui_setting_battery;
extern lv_obj_t *ui_standby_temp_label;
extern lv_obj_t *ui_standby_humi_label;
extern lv_obj_t *ui_standby_weather_img;

/* Weather icons */
LV_IMG_DECLARE(img_sun_120);
LV_IMG_DECLARE(img_cloudy_129);
LV_IMG_DECLARE(img_rain_112);
LV_IMG_DECLARE(img_small_rain_139);
LV_IMG_DECLARE(img_snow_105);
LV_IMG_DECLARE(img_thunder_110);
LV_IMG_DECLARE(img_thundershower_143);
LV_IMG_DECLARE(img_windy_114);

/* ============ AUTO-STANDBY (non-touch) ============ */
void ui_auto_standby_cb(lv_timer_t *timer);
void ui_standby_return_cb(lv_timer_t *timer);
void ui_reset_idle_timer(void);

/* ============ EVENT HANDLERS ============ */
void home_screen_loaded(lv_event_t *e);
void home_screen_unloaded(lv_event_t *e);
void setting_screen_loaded(lv_event_t *e);
void setting_screen_unloaded(lv_event_t *e);
void standby_screen_loaded(lv_event_t *e);
void standby_screen_unloaded(lv_event_t *e);
void volume_bar_value_changed(lv_event_t *e);
void brightness_bar_value_changed(lv_event_t *e);
void theme_button_changed(lv_event_t *e);
void reset_button_callback(lv_event_t *e);

/* ============ IMAGES ============ */
LV_IMG_DECLARE(ui_img_image_icon_wifi_wifi_connect_30_png);
LV_IMG_DECLARE(ui_img_image_icon_wifi_wifi_disconnect_30_png);
LV_IMG_DECLARE(ui_img_image_heads_user_24_png);
LV_IMG_DECLARE(ui_img_image_heads_ai_24_png);
LV_IMG_DECLARE(ui_img_image_icon_back_32_png);
LV_IMG_DECLARE(ui_img_image_icon_volume_32_png);
LV_IMG_DECLARE(ui_img_image_icon_brightness_32_png);

/* ============ GIF EMOJI ANIMATIONS ============ */
extern lv_image_dsc_t gif_blink;
extern lv_image_dsc_t gif_happy;
extern lv_image_dsc_t gif_sad;
extern lv_image_dsc_t gif_anger;
extern lv_image_dsc_t gif_surprise;
extern lv_image_dsc_t gif_sleep;
extern lv_image_dsc_t gif_wakeup;
extern lv_image_dsc_t gif_left;
extern lv_image_dsc_t gif_right;
extern lv_image_dsc_t gif_center;
extern lv_image_dsc_t gif_wink;
extern lv_image_dsc_t gif_heart_eyes;
extern lv_image_dsc_t gif_rolling;
extern lv_image_dsc_t gif_zigzag;
extern lv_image_dsc_t gif_rainbow;
extern lv_image_dsc_t gif_neutral;
extern lv_image_dsc_t gif_confused;
extern lv_image_dsc_t gif_thinking;
extern lv_image_dsc_t gif_happy2;
/* ============ FONTS ============ */
LV_FONT_DECLARE(ui_font_puhui_18_2);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
