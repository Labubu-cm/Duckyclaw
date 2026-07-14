/**
 * @file tool_weather.h
 * @brief MCP weather tool — exposes cached Tuya cloud weather data
 * @version 0.1
 * @date 2026-07-06
 *
 * The Tuya cloud fetches weather every 30 min (in tuya_main.c via
 * tuya_weather_get_current_conditions).  This module caches the
 * latest result and exposes it as a fast (zero-latency) MCP tool:
 *   - get_weather: returns temperature, feels-like, weather, humidity,
 *                  pressure, UV index as a human-readable string.
 *
 * tuya_main.c must call weather_update_cache() after each successful
 * fetch so the MCP tool always returns the freshest data.
 *
 * @copyright Copyright (c) 2021-2026 Tuya Inc. All Rights Reserved.
 */

#ifndef __TOOL_WEATHER_H__
#define __TOOL_WEATHER_H__

#include "tuya_cloud_types.h"
#include "tuya_weather.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Update the cached weather from freshly-fetched conditions.
 *
 * Call this in tuya_main.c right after tuya_weather_get_current_conditions()
 * succeeds.  The MCP get_weather tool will return this cached data instantly.
 *
 * @param[in] cond  Pointer to the conditions struct returned by Tuya cloud
 */
void weather_update_cache(const WEATHER_CURRENT_CONDITIONS_T *cond);

/**
 * @brief Register the weather MCP tool with the MCP server.
 * @return OPRT_OK on success, error code on failure
 */
OPERATE_RET tool_weather_register(void);

#ifdef __cplusplus
}
#endif

#endif /* __TOOL_WEATHER_H__ */
