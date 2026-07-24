/**
 * @file gesture.h
 * @brief MPU6050 gesture recognition → emotion display
 *
 * Runs a background task that reads MPU6050 accelerometer at 20Hz,
 * detects taps, direction, and shake, then maps them to emotion
 * strings sent via app_display_send_msg(TY_DISPLAY_TP_EMOTION, ...).
 *
 * @copyright Copyright (c) 2021-2025 Tuya Inc. All Rights Reserved.
 */

#ifndef __GESTURE_H__
#define __GESTURE_H__

#include "tuya_cloud_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize gesture recognition (I2C + MPU6050 + task)
 * @return OPRT_OK on success
 */
OPERATE_RET gesture_init(void);

#ifdef __cplusplus
}
#endif

#endif /* __GESTURE_H__ */
