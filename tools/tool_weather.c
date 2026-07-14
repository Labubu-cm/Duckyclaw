/**
 * @file tool_weather.c
 * @brief MCP weather tool — cached Tuya cloud weather data
 * @version 0.1
 * @date 2026-07-06
 *
 * MCP tool: get_weather
 *   - Returns cached weather conditions from the Tuya cloud.
 *   - The cache is refreshed every 30 min by tuya_main.c via
 *     weather_update_cache().
 *   - Returns a human-readable string, e.g.:
 *     "Weather: Sunny | Temperature: 26°C (feels 28°C) | Humidity: 55% | Pressure: 1013 mbar | UV: 5"
 *
 * Reference: tool_sensor.c for MCP tool registration pattern.
 *
 * @copyright Copyright (c) 2021-2026 Tuya Inc. All Rights Reserved.
 */

#include "tool_weather.h"
#include "ai_mcp_server.h"

#include "tal_api.h"
#include "tal_mutex.h"
#include <string.h>
#include <stdio.h>

/* ================================================================
 *  Weather cache
 * ================================================================ */

/* Weather cache + mutex (updated by background weather refresh thread,
 * read by MCP tool handler — protect concurrent access) */
static MUTEX_HANDLE                s_weather_mutex  = NULL;
static WEATHER_CURRENT_CONDITIONS_T s_weather;
static bool                         s_weather_valid = false;

void weather_update_cache(const WEATHER_CURRENT_CONDITIONS_T *cond)
{
    if (!cond) return;
    if (s_weather_mutex) tal_mutex_lock(s_weather_mutex);
    memcpy(&s_weather, cond, sizeof(s_weather));
    s_weather_valid = true;
    if (s_weather_mutex) tal_mutex_unlock(s_weather_mutex);
}

/* ================================================================
 *  Weather code → human-readable name
 * ================================================================ */

static const char *__weather_code_to_name(int code)
{
    switch (code) {
        case TW_WEATHER_SUNNY:                  return "Sunny";
        case TW_WEATHER_MOSTLY_CLEAR:           return "Mostly Clear";
        case TW_WEATHER_CLEAR:                  return "Clear";
        case TW_WEATHER_PARTLY_CLOUDY:          return "Partly Cloudy";
        case TW_WEATHER_CLOUDY:                 return "Cloudy";
        case TW_WEATHER_OVERCAST:               return "Overcast";
        case TW_WEATHER_FOG:                    return "Fog";
        case TW_WEATHER_FREEZING_FOG:           return "Freezing Fog";
        case TW_WEATHER_LIGHT_RAIN:             return "Light Rain";
        case TW_WEATHER_RAIN:                   return "Rain";
        case TW_WEATHER_MODERATE_RAIN:          return "Moderate Rain";
        case TW_WEATHER_LIGHT_TO_MODERATE_RAIN: return "Light-Moderate Rain";
        case TW_WEATHER_HEAVY_RAIN:             return "Heavy Rain";
        case TW_WEATHER_MODERATE_TO_HEAVY_RAIN: return "Moderate-Heavy Rain";
        case TW_WEATHER_HEAVY_RAIN_TO_RAINSTORM:return "Heavy Rain to Rainstorm";
        case TW_WEATHER_RAINSTORM:              return "Rainstorm";
        case TW_WEATHER_DOWNPOUR:               return "Downpour";
        case TW_WEATHER_EXTREME_RAINSTORM:      return "Extreme Rainstorm";
        case TW_WEATHER_SHOWER:                 return "Shower";
        case TW_WEATHER_LIGHT_SHOWER:           return "Light Shower";
        case TW_WEATHER_HEAVY_SHOWER:           return "Heavy Shower";
        case TW_WEATHER_ISOLATED_SHOWER:        return "Isolated Shower";
        case TW_WEATHER_THUNDERSTORM:           return "Thunderstorm";
        case TW_WEATHER_THUNDERSHOWER:          return "Thundershower";
        case TW_WEATHER_THUNDER_AND_LIGHTNING:  return "Thunder & Lightning";
        case TW_WEATHER_THUNDERSHOWER_AND_HAIL: return "Thundershower & Hail";
        case TW_WEATHER_HAIL:                   return "Hail";
        case TW_WEATHER_SLEET:                  return "Sleet";
        case TW_WEATHER_ICE_PELLETS:            return "Ice Pellets";
        case TW_WEATHER_FREEZING_RAIN:          return "Freezing Rain";
        case TW_WEATHER_LIGHT_SNOW:             return "Light Snow";
        case TW_WEATHER_SNOW:                   return "Snow";
        case TW_WEATHER_MODERATE_SNOW:          return "Moderate Snow";
        case TW_WEATHER_LIGHT_TO_MODERATE_SNOW: return "Light-Moderate Snow";
        case TW_WEATHER_HEAVY_SNOW:             return "Heavy Snow";
        case TW_WEATHER_BLIZZARD:               return "Blizzard";
        case TW_WEATHER_SNOW_SHOWER:            return "Snow Shower";
        case TW_WEATHER_LIGHT_SNOW_SHOWER:      return "Light Snow Shower";
        case TW_WEATHER_SANDSTORM:              return "Sandstorm";
        case TW_WEATHER_STRONG_SANDSTORM:       return "Strong Sandstorm";
        case TW_WEATHER_SAND_BLOWING:           return "Blowing Sand";
        case TW_WEATHER_DUST:                   return "Dust";
        case TW_WEATHER_DUST_DEVIL:             return "Dust Devil";
        case TW_WEATHER_HAZE:                   return "Haze";
        case TW_WEATHER_NEEDLE_ICE:             return "Needle Ice";
        default:                                return "Unknown";
    }
}

/* ================================================================
 *  Result buffer
 * ================================================================ */

#define RESULT_BUF    256

/* ================================================================
 *  MCP tool callback: get_weather
 * ================================================================ */

static OPERATE_RET __tool_get_weather(const MCP_PROPERTY_LIST_T *properties,
                                       MCP_RETURN_VALUE_T *ret_val,
                                       void *user_data)
{
    (void)properties;
    (void)user_data;

    int weather_code;
    int temp, real_feel, humi, mbar, uvi;

    if (s_weather_mutex) tal_mutex_lock(s_weather_mutex);
    bool valid = s_weather_valid;
    if (valid) {
        weather_code = s_weather.weather;
        temp     = s_weather.temp;
        real_feel = s_weather.real_feel;
        humi     = s_weather.humi;
        mbar     = s_weather.mbar;
        uvi      = s_weather.uvi;
    }
    if (s_weather_mutex) tal_mutex_unlock(s_weather_mutex);

    if (!valid) {
        ai_mcp_return_value_set_str(ret_val,
            "Weather data not available yet. "
            "The device is still waiting for the first cloud fetch "
            "(occurs after time sync, up to 30 minutes after boot).");
        return OPRT_OK;     /* not a hardware error — just no data yet */
    }

    char buf[RESULT_BUF];
    snprintf(buf, sizeof(buf),
             "Weather: %s | Temperature: %d°C (feels %d°C) | "
             "Humidity: %d%% | Pressure: %d mbar | UV: %d",
             __weather_code_to_name(weather_code),
             temp, real_feel, humi, mbar, uvi);

    ai_mcp_return_value_set_str(ret_val, buf);
    PR_INFO("[WEATHER] MCP get_weather → %s", buf);
    return OPRT_OK;
}

/* ================================================================
 *  Tool registration
 * ================================================================ */

OPERATE_RET tool_weather_register(void)
{
    OPERATE_RET rt = OPRT_OK;

    if (!s_weather_mutex) {
        rt = tal_mutex_create_init(&s_weather_mutex);
        if (rt != OPRT_OK) {
            PR_ERR("[WEATHER] mutex init failed: %d", rt);
            return rt;
        }
    }

    TUYA_CALL_ERR_RETURN(
        AI_MCP_TOOL_ADD(
            "get_weather",
            "Get the current outdoor weather conditions for the device's "
            "location (fetched from Tuya cloud, refreshed every 30 minutes). "
            "Returns: weather description, temperature (°C), feels-like "
            "temperature, humidity (%%), atmospheric pressure (mbar), and "
            "UV index. "
            "Use this when the user asks about weather — \"今天天气怎么样?\", "
            "\"外面热吗?\", \"需要带伞吗?\", \"出门穿什么?\" etc. "
            "For rain-related queries, check the weather description for "
            "rain/thunderstorm/shower keywords.",
            __tool_get_weather, NULL
        )
    );

    PR_DEBUG("[WEATHER] Tool registered: get_weather");
    return rt;
}
