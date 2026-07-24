/**
 * @file tool_smart_home.h
 * @brief MCP smart home simulation tools for DuckyClaw (T5 platform)
 * @version 0.2
 * @date 2026-06-30
 *
 * @copyright Copyright (c) 2021-2026 Tuya Inc. All Rights Reserved.
 *
 * Simulates 5 smart home devices using physical peripherals on a breadboard:
 *   - Living room light  → GPIO P16 (yellow LED)
 *   - Bedroom light      → GPIO P14 (blue LED)
 *   - Color bulb         → RGB LED via 3-channel PWM (P24/P25/P8)
 *   - Curtain            → Servo SG90 via PWM (P32)
 *   - Doorbell           → Active buzzer via PWM (P19)
 *
 * Exposes two MCP tools:
 *   - smart_home_control : on/off/toggle/set_color/open/close/ring
 *   - smart_home_status  : query all device states
 *
 * Also exposes control functions and state for DP reporting in tuya_main.c.
 */

#ifndef __TOOL_SMART_HOME_H__
#define __TOOL_SMART_HOME_H__

#include "tuya_cloud_types.h"
#include "ai_mcp_server.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---------------------------------------------------------------------------
 * Device enum for DP report callbacks
 * --------------------------------------------------------------------------- */

typedef enum {
    SMART_HOME_DEV_LIGHT_LIVING = 0,
    SMART_HOME_DEV_LIGHT_BEDROOM,
    SMART_HOME_DEV_COLOR_BULB,
    SMART_HOME_DEV_COLOR_BULB_RGB,
    SMART_HOME_DEV_AIR_CONDITIONER,
    SMART_HOME_DEV_DOORBELL,
} SMART_HOME_DEV_E;

/* ---------------------------------------------------------------------------
 * Device state (mirrors the internal state in tool_smart_home.c)
 * --------------------------------------------------------------------------- */

typedef struct {
    bool    light_living_on;
    bool    light_bedroom_on;
    bool    color_bulb_on;
    uint8_t color_r;
    uint8_t color_g;
    uint8_t color_b;
    bool    air_conditioner_on;
    uint8_t air_conditioner_speed;
    uint8_t curtain_angle; /* Legacy source compatibility; not reported. */
    bool    doorbell_ringing;
} SMART_HOME_STATE_T;

/* ---------------------------------------------------------------------------
 * Function declarations
 * --------------------------------------------------------------------------- */

/**
 * @brief Register all smart home MCP tools
 *
 * Registers smart_home_control and smart_home_status tools with
 * the MCP server.
 *
 * @return OPERATE_RET OPRT_OK on success, error code on failure
 */
OPERATE_RET tool_smart_home_register(void);

/**
 * @brief Get a snapshot of current device state
 * @param[out] out Pointer to state struct to fill
 */
void smart_home_get_state(SMART_HOME_STATE_T *out);

/**
 * @brief Device control functions — exposed for App DP reverse control
 * @return OPRT_OK on hardware success, error code on failure
 */
OPERATE_RET smart_home_set_light_living(bool on);
OPERATE_RET smart_home_set_light_bedroom(bool on);
OPERATE_RET smart_home_set_color_bulb(bool on);
OPERATE_RET smart_home_set_color_bulb_rgb(uint8_t r, uint8_t g, uint8_t b);
OPERATE_RET smart_home_set_air_conditioner(bool on);
OPERATE_RET smart_home_set_air_conditioner_speed(int speed_percent);
OPERATE_RET smart_home_set_doorbell(bool on);

/* ---------------------------------------------------------------------------
 * DP report hook — implemented by tuya_main.c
 *
 * Called by tool_smart_home.c after every device state change.
 * tuya_main.c must provide the implementation that maps device enum
 * to DP ID and calls tuya_iot_dp_obj_report().
 * --------------------------------------------------------------------------- */
extern void smart_home_on_device_changed(SMART_HOME_DEV_E device);

#ifdef __cplusplus
}
#endif

#endif /* __TOOL_SMART_HOME_H__ */
