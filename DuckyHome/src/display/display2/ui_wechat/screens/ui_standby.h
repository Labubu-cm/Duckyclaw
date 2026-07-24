#ifndef UI_STANDBY_H
#define UI_STANDBY_H

#include "lvgl/lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

extern void ui_standby_screen_init(void);
extern void ui_standby_screen_destroy(void);

extern lv_obj_t *ui_standby;

void ui_standby_refresh_time(void);
void ui_standby_update_sensor(const char *weather, int temp, int humi);

/* Called by ui_set_emotion() to show a gesture-triggered GIF on the
 * standby screen without switching away from it. */
void standby_show_emotion(const void *src);

/* Called by gif_freeze_cb to pause the standby GIF after a few loops. */
void standby_freeze_emotion(void);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
