/**
 * @file app_display.h
 * @brief Header file for Chat Bot Display System
 */

#ifndef __APP_DISPLAY_YOUR_CHAT_BOT_H__
#define __APP_DISPLAY_YOUR_CHAT_BOT_H__

#include "tuya_cloud_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/***********************************************************
************************macro define************************
***********************************************************/

/***********************************************************
***********************typedef define***********************
***********************************************************/
typedef enum {
    TY_DISPLAY_TP_EMOTION = 0,
    TY_DISPLAY_TP_STATUS,
    TY_DISPLAY_TP_USER_MSG,
    TY_DISPLAY_TP_ASSISTANT_MSG,
    TY_DISPLAY_TP_SYSTEM_MSG,
    TY_DISPLAY_TP_SENSOR,      /* SHT31 temperature & humidity sensor data */
    TY_DISPLAY_TP_WEATHER,     /* Tuya cloud weather data */
    TY_DISPLAY_TP_BATTERY,     /* Battery percentage + charging status */
    TY_DISPLAY_TP_MAX
} TY_DISPLAY_TYPE_E;

/***********************************************************
********************function declaration********************
***********************************************************/

/**
 * @brief Initialize the display system (LVGL + WeChat UI)
 */
OPERATE_RET app_display_init(void);

/**
 * @brief Send display message to the display task
 */
OPERATE_RET app_display_send_msg(TY_DISPLAY_TYPE_E type, uint8_t *data, int len);

/**
 * @brief Start camera preview on the display
 */
OPERATE_RET app_display_camera_start(uint16_t width, uint16_t height);

/**
 * @brief Flush camera frame buffer to display
 */
OPERATE_RET app_display_camera_flush(uint8_t *data, uint16_t width, uint16_t height);

/**
 * @brief End camera preview and restore LVGL
 */
OPERATE_RET app_display_camera_end(void);

#ifdef __cplusplus
}
#endif

#endif /* __APP_DISPLAY_YOUR_CHAT_BOT_H__ */
