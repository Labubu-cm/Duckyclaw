/**
 * @file tool_sensor.c
 * @brief MCP sensor tool implementation — SHT31 temperature & humidity
 * @version 0.1
 * @date 2026-07-06
 *
 * MCP tool: read_sensor
 *   - Reads temperature (Celsius) and humidity (%RH) from the onboard
 *     SHT31 sensor via I2C0 (GPIO20 SCL / GPIO21 SDA).
 *   - Returns a human-readable status string, e.g.:
 *     "Temperature: 26.3°C | Humidity: 58.2%"
 *
 * Reference: tool_smart_home.c for MCP tool registration pattern.
 *
 * @copyright Copyright (c) 2021-2026 Tuya Inc. All Rights Reserved.
 */

#include "tool_sensor.h"
#include "sht31.h"
#include "ai_mcp_server.h"

#include "tal_api.h"
#include <string.h>
#include <stdio.h>

/* ================================================================
 *  Hardware constants (match tuya_main.c)
 * ================================================================ */

#define SENSOR_I2C_PORT           0            /* I2C0 — GPIO20/21         */

/* ================================================================
 *  Result buffer
 * ================================================================ */

#define RESULT_BUF                128

/* ================================================================
 *  MCP tool callback: read_sensor
 * ================================================================ */

static OPERATE_RET __tool_read_sensor(const MCP_PROPERTY_LIST_T *properties,
                                       MCP_RETURN_VALUE_T *ret_val,
                                       void *user_data)
{
    (void)properties;
    (void)user_data;

    float temp_c  = 0.0f;
    float humi_rh = 0.0f;
    char  buf[RESULT_BUF];

    OPERATE_RET rt = sht31_read_temp_humi(SENSOR_I2C_PORT, &temp_c, &humi_rh);
    if (rt != OPRT_OK) {
        snprintf(buf, sizeof(buf),
                 "Sensor read failed (code=%d). "
                 "The SHT31 may be disconnected or initialising.", rt);
        ai_mcp_return_value_set_str(ret_val, buf);
        return rt;
    }

    /* Format: "Temperature: 26.3°C | Humidity: 58.2%" */
    snprintf(buf, sizeof(buf),
             "Temperature: %.1f°C | Humidity: %.1f%%",
             (double)temp_c, (double)humi_rh);
    ai_mcp_return_value_set_str(ret_val, buf);

    PR_INFO("[SENSOR] MCP read_sensor → %s", buf);
    return OPRT_OK;
}

/* ================================================================
 *  Tool registration
 * ================================================================ */

OPERATE_RET tool_sensor_register(void)
{
    OPERATE_RET rt = OPRT_OK;

    TUYA_CALL_ERR_RETURN(
        AI_MCP_TOOL_ADD(
            "read_sensor",
            "Read the current temperature (Celsius) and relative humidity "
            "(%) from the onboard SHT31 sensor. "
            "Use this when the user asks about room conditions — \"how hot "
            "is it?\", \"is it humid?\", \"what's the temperature?\", etc. "
            "Returns a single string like \"Temperature: 26.3°C | Humidity: 58.2%\".",
            __tool_read_sensor, NULL
        )
    );

    PR_DEBUG("[SENSOR] Tool registered: read_sensor");
    return rt;
}
