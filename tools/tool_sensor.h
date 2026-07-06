/**
 * @file tool_sensor.h
 * @brief MCP sensor tool — expose SHT31 temperature & humidity readings
 * @version 0.1
 * @date 2026-07-06
 *
 * Registers a single MCP tool:
 *   - read_sensor: read temperature (°C) and humidity (%RH) from SHT31
 *
 * The SHT31 is on I2C0 (GPIO20=SCL, GPIO21=SDA), addr 0x44.
 *
 * @copyright Copyright (c) 2021-2026 Tuya Inc. All Rights Reserved.
 */

#ifndef __TOOL_SENSOR_H__
#define __TOOL_SENSOR_H__

#include "tuya_cloud_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Register the sensor MCP tools with the MCP server.
 * @return OPRT_OK on success, error code on failure
 */
OPERATE_RET tool_sensor_register(void);

#ifdef __cplusplus
}
#endif

#endif /* __TOOL_SENSOR_H__ */
