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

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
