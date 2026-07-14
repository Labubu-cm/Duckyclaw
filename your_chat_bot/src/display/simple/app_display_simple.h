#ifndef __APP_DISPLAY_SIMPLE_H__
#define __APP_DISPLAY_SIMPLE_H__

#include "tuya_cloud_types.h"

void app_display_init(void);
void app_display_show_title(const char *title);
void app_display_show_status(const char *line1, const char *line2);
void app_display_show_network(int connected, int rssi);
void app_display_show_volume(uint8_t vol);

#endif
