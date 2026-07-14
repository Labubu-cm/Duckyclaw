#ifndef UI_HOME_H
#define UI_HOME_H

#include "lvgl/lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

extern void ui_home_screen_init(void);
extern void ui_home_screen_destroy(void);
extern void ui_event_home(lv_event_t *e);

extern lv_obj_t *ui_home;
extern lv_obj_t *ui_home_emoji;
extern lv_obj_t *ui_home_status_label;
extern lv_obj_t *ui_home_icon;
extern lv_obj_t *ui_home_chat;

/* API functions called by app_display.c */
void ui_set_emotion(const char *emotion);
void ui_setting_wifi_update(uint8_t connected);
void ui_set_device_status(const char *status);
void ui_set_user_msg(const char *msg);
void ui_set_assistant_msg(const char *msg);
void ui_set_system_msg(const char *msg);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
