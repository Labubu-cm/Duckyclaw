/**
 * @file tool_smart_home.c
 * @brief MCP smart home simulation tools for DuckyClaw (T5 platform)
 * @version 0.1
 * @date 2026-06-22
 *
 * @copyright Copyright (c) 2021-2026 Tuya Inc. All Rights Reserved.
 *
 * Simulates 5 smart home devices using physical peripherals:
 *   - Living room light  → GPIO P16 (yellow LED)
 *   - Bedroom light      → GPIO P14 (blue LED)
 *   - Color bulb         → RGB LED, 3-channel PWM (P24-R, P25-G, P8-B)
 *   - Curtain            → Servo SG90 PWM (P32, 50 Hz)
 *   - Doorbell           → Active buzzer PWM (P19, 2000 Hz)
 *
 * MCP tools:
 *   smart_home_control  — control any device
 *   smart_home_status   — query all device states
 *
 * Reference: tool_hw.c for GPIO / PWM / servo patterns.
 */

#include "tool_smart_home.h"
#include "ai_mcp_server.h"

#if defined(ENABLE_CHAT_DISPLAY2) && (ENABLE_CHAT_DISPLAY2 == 1)
#include "app_display.h"
#endif

#include "tal_api.h"
#include "tkl_gpio.h"
#include "tkl_pwm.h"

#include <string.h>
#include <stdio.h>
#include <stdlib.h>

/* ================================================================
 *  Pin & hardware definitions
 * ================================================================ */

/* --- LED lights (GPIO output) --- */
#define PIN_LIGHT_LIVING        16    /* Living room light — yellow LED  */
#define PIN_LIGHT_BEDROOM       14    /* Bedroom light — blue LED        */

/* --- RGB color bulb (3-channel PWM, common-cathode, HIGH = on) --- */
#define PIN_COLOR_BULB_R        24    /* Red channel   → PWM port 1      */
#define PIN_COLOR_BULB_G        25    /* Green channel → PWM port 8      */
#define PIN_COLOR_BULB_B         8    /* Blue channel  → PWM port 6      */

/* --- PWM port numbers for color bulb (from T5 s_pwm_map) --- */
#define PWM_PORT_COLOR_R         1    /* P24 → PWMG0_PWM4                */
#define PWM_PORT_COLOR_G         8    /* P25 → PWMG0_PWM5                */
#define PWM_PORT_COLOR_B         6    /* P8  → PWMG0_PWM2                */

/* --- Curtain servo --- */
#define PIN_CURTAIN_SERVO       32    /* Signal line → PWM port 2        */
#define PWM_PORT_CURTAIN         2    /* P32 → PWMG1_PWM0                */
#define CURTAIN_ANGLE_CLOSE      0    /* Fully closed (0°)               */
#define CURTAIN_ANGLE_OPEN     180    /* Fully open (180°)               */

/* --- Servo PWM timing (50 Hz, pulse 0.5–2.5 ms → duty 250–1250) --- */
#define SERVO_FREQ_HZ           50
#define SERVO_DUTY_MIN         250    /* 0.5 ms pulse at 20 ms period    */
#define SERVO_DUTY_MAX        1250    /* 2.5 ms pulse at 20 ms period    */

/* --- Doorbell buzzer --- */
#define PIN_DOORBELL_BUZZER     19    /* Signal line → PWM port 5        */
#define PWM_PORT_DOORBELL        5    /* P19 → PWMG0_PWM1                */
#define DOORBELL_FREQ_HZ      2000    /* Buzzer frequency (Hz)           */

/* --- Result buffer --- */
#define RESULT_BUF              512

/* --- PWM full-scale --- */
#define PWM_CYCLE             10000    /* 0-10000 = 0-100% duty           */

/* ================================================================
 *  Device state (struct defined in tool_smart_home.h)
 * ================================================================ */

static SMART_HOME_STATE_T s_state = {0};

/* ================================================================
 *  Internal helpers — property access
 * ================================================================ */

/**
 * @brief Get string property from MCP property list
 * @param[in]  props  Property list
 * @param[in]  name   Property name
 * @return Pointer to string value, or NULL if not found / wrong type
 */
static const char *__get_str_prop(const MCP_PROPERTY_LIST_T *props,
                                  const char *name)
{
    const MCP_PROPERTY_T *p = ai_mcp_property_list_find(props, name);
    if (!p || p->type != MCP_PROPERTY_TYPE_STRING) {
        return NULL;
    }
    return p->default_val.str_val;
}

/* ================================================================
 *  GPIO helpers
 * ================================================================ */

/**
 * @brief Configure a pin as push-pull output and drive it HIGH or LOW.
 */
static OPERATE_RET __gpio_write(int pin, bool high)
{
    TUYA_GPIO_BASE_CFG_T cfg = {
        .mode   = TUYA_GPIO_PUSH_PULL,
        .direct = TUYA_GPIO_OUTPUT,
        .level  = high ? TUYA_GPIO_LEVEL_HIGH : TUYA_GPIO_LEVEL_LOW,
    };

    OPERATE_RET rt = tkl_gpio_init((TUYA_GPIO_NUM_E)pin, &cfg);
    if (rt != OPRT_OK) {
        PR_ERR("[SMART_HOME] gpio_init P%d failed, code %d", pin, rt);
        return rt;
    }

    rt = tkl_gpio_write((TUYA_GPIO_NUM_E)pin,
                        high ? TUYA_GPIO_LEVEL_HIGH : TUYA_GPIO_LEVEL_LOW);
    if (rt != OPRT_OK) {
        PR_ERR("[SMART_HOME] gpio_write P%d failed, code %d", pin, rt);
    }
    return rt;
}

/* ================================================================
 *  PWM helpers
 * ================================================================ */

/**
 * @brief Initialise a PWM channel with given frequency and duty,
 *        then start output.
 *
 * @param port     PWM port number (0–11 on T5)
 * @param freq_hz  Frequency in Hz
 * @param duty     Duty cycle (0–10000)
 * @return OPRT_OK on success
 */
static OPERATE_RET __pwm_init_and_start(int port, uint32_t freq_hz, uint32_t duty)
{
    TUYA_PWM_BASE_CFG_T cfg = {
        .duty       = duty,
        .cycle      = PWM_CYCLE,
        .frequency  = freq_hz,
        .polarity   = TUYA_PWM_POSITIVE,
        .count_mode = TUYA_PWM_CNT_UP,
    };

    OPERATE_RET rt = tkl_pwm_init((TUYA_PWM_NUM_E)port, &cfg);
    if (rt != OPRT_OK) {
        PR_ERR("[SMART_HOME] pwm_init port %d failed, code %d", port, rt);
        return rt;
    }

    rt = tkl_pwm_start((TUYA_PWM_NUM_E)port);
    if (rt != OPRT_OK) {
        PR_ERR("[SMART_HOME] pwm_start port %d failed, code %d", port, rt);
    }
    return rt;
}

/**
 * @brief Update duty cycle of a running PWM channel.
 */
static OPERATE_RET __pwm_update_duty(int port, uint32_t duty)
{
    OPERATE_RET rt = tkl_pwm_duty_set((TUYA_PWM_NUM_E)port, duty);
    if (rt != OPRT_OK) {
        PR_ERR("[SMART_HOME] pwm_duty_set port %d failed, code %d", port, rt);
    }
    return rt;
}

/**
 * @brief Stop and deinit a PWM channel.
 */
static void __pwm_stop(int port)
{
    tkl_pwm_stop((TUYA_PWM_NUM_E)port);
    tkl_pwm_deinit((TUYA_PWM_NUM_E)port);
}

/* ================================================================
 *  Device control functions
 * ================================================================ */

/* --- Living room light (GPIO P16) --- */

void smart_home_set_light_living(bool on)
{
    PR_NOTICE("[SMART_HOME] light_living → %s", on ? "ON" : "OFF");
    __gpio_write(PIN_LIGHT_LIVING, on);
    s_state.light_living_on = on;
}

static void __toggle_light_living(void)
{
    smart_home_set_light_living(!s_state.light_living_on);
}

/* --- Bedroom light (GPIO P14) --- */

void smart_home_set_light_bedroom(bool on)
{
    PR_NOTICE("[SMART_HOME] light_bedroom → %s", on ? "ON" : "OFF");
    __gpio_write(PIN_LIGHT_BEDROOM, on);
    s_state.light_bedroom_on = on;
}

static void __toggle_light_bedroom(void)
{
    smart_home_set_light_bedroom(!s_state.light_bedroom_on);
}

/* --- Color bulb (3-channel PWM) --- */

void smart_home_set_color_bulb_rgb(uint8_t r, uint8_t g, uint8_t b)
{
    uint32_t duty_r = (uint32_t)r * PWM_CYCLE / 255;
    uint32_t duty_g = (uint32_t)g * PWM_CYCLE / 255;
    uint32_t duty_b = (uint32_t)b * PWM_CYCLE / 255;

    PR_NOTICE("[SMART_HOME] color_bulb → R=%d G=%d B=%d  (duty: %d/%d/%d)",
              r, g, b, duty_r, duty_g, duty_b);

    /* Init + start all three channels at 1000 Hz */
    __pwm_init_and_start(PWM_PORT_COLOR_R, 1000, duty_r);
    __pwm_init_and_start(PWM_PORT_COLOR_G, 1000, duty_g);
    __pwm_init_and_start(PWM_PORT_COLOR_B, 1000, duty_b);

    /* Update duties (in case channels were already running) */
    __pwm_update_duty(PWM_PORT_COLOR_R, duty_r);
    __pwm_update_duty(PWM_PORT_COLOR_G, duty_g);
    __pwm_update_duty(PWM_PORT_COLOR_B, duty_b);

    s_state.color_r = r;
    s_state.color_g = g;
    s_state.color_b = b;
    s_state.color_bulb_on = (r > 0 || g > 0 || b > 0);
}

void smart_home_set_color_bulb(bool on)
{
    if (on) {
        /* Restore last known color, or default warm white */
        uint8_t r = s_state.color_r > 0 ? s_state.color_r : 255;
        uint8_t g = s_state.color_g > 0 ? s_state.color_g : 255;
        uint8_t b = s_state.color_b > 0 ? s_state.color_b : 255;
        smart_home_set_color_bulb_rgb(r, g, b);
    } else {
        smart_home_set_color_bulb_rgb(0, 0, 0);
    }
}

static void __toggle_color_bulb(void)
{
    smart_home_set_color_bulb(!s_state.color_bulb_on);
}

/**
 * @brief Parse "R,G,B" string into three uint8_t values.
 * @return true on success
 */
static bool __parse_rgb(const char *value, uint8_t *r, uint8_t *g, uint8_t *b)
{
    if (!value || !r || !g || !b) return false;

    char buf[32];
    strncpy(buf, value, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';

    /* Expected format: "255,147,41" */
    char *token;
    int vals[3] = {0, 0, 0};
    int i = 0;

    token = strtok(buf, ",");
    while (token && i < 3) {
        vals[i++] = atoi(token);
        token = strtok(NULL, ",");
    }

    if (i < 3) return false;

    /* Clamp to 0-255 */
    *r = (uint8_t)(vals[0] < 0 ? 0 : (vals[0] > 255 ? 255 : vals[0]));
    *g = (uint8_t)(vals[1] < 0 ? 0 : (vals[1] > 255 ? 255 : vals[1]));
    *b = (uint8_t)(vals[2] < 0 ? 0 : (vals[2] > 255 ? 255 : vals[2]));
    return true;
}

/* --- Curtain (servo PWM at 50 Hz) --- */

void smart_home_set_curtain_angle(int angle)
{
    if (angle < 0)   angle = 0;
    if (angle > 180) angle = 180;

    int duty = SERVO_DUTY_MIN +
               angle * (SERVO_DUTY_MAX - SERVO_DUTY_MIN) / 180;

    PR_NOTICE("[SMART_HOME] curtain → %d°  (duty=%d)", angle, duty);

    __pwm_init_and_start(PWM_PORT_CURTAIN, SERVO_FREQ_HZ, (uint32_t)duty);
    __pwm_update_duty(PWM_PORT_CURTAIN, (uint32_t)duty);

    s_state.curtain_angle = (uint8_t)angle;
}

/* --- Doorbell (buzzer PWM) --- */

void smart_home_set_doorbell(bool on)
{
    PR_NOTICE("[SMART_HOME] doorbell → %s", on ? "RINGING" : "OFF");

    if (on) {
        /* 50% duty at 2000 Hz */
        __pwm_init_and_start(PWM_PORT_DOORBELL, DOORBELL_FREQ_HZ, PWM_CYCLE / 2);
        s_state.doorbell_ringing = true;
    } else {
        __pwm_stop(PWM_PORT_DOORBELL);
        s_state.doorbell_ringing = false;
    }
}

/* ================================================================
 *  MCP tool callbacks
 * ================================================================ */

/**
 * @brief smart_home_control tool callback
 *
 * Controls any simulated smart home device.
 *
 * Parameters:
 *   device (string) — light_living | light_bedroom | color_bulb | curtain | doorbell
 *   action (string) — on | off | toggle | set_color | open | close | set_angle | ring | stop
 *   value  (string) — optional; colour "R,G,B" for set_color, angle string for set_angle
 *
 * @return OPRT_OK on success
 */
static OPERATE_RET __tool_smart_home_control(const MCP_PROPERTY_LIST_T *properties,
                                              MCP_RETURN_VALUE_T *ret_val,
                                              void *user_data)
{
    const char *device = __get_str_prop(properties, "device");
    const char *action = __get_str_prop(properties, "action");
    const char *value  = __get_str_prop(properties, "value");

    char buf[RESULT_BUF];

    if (!device || !action) {
        ai_mcp_return_value_set_str(ret_val,
            "error: missing required parameter 'device' or 'action'");
        return OPRT_INVALID_PARM;
    }

    PR_NOTICE("[SMART_HOME] control: device=%s action=%s value=%s",
              device, action, value ? value : "(none)");

    /* ================================================================
     *  Living room light
     * ================================================================ */
    if (strcmp(device, "light_living") == 0) {

        if (strcmp(action, "on") == 0) {
            smart_home_set_light_living(true);
            snprintf(buf, sizeof(buf), "Living room light is now ON");
        } else if (strcmp(action, "off") == 0) {
            smart_home_set_light_living(false);
            snprintf(buf, sizeof(buf), "Living room light is now OFF");
        } else if (strcmp(action, "toggle") == 0) {
            __toggle_light_living();
            snprintf(buf, sizeof(buf), "Living room light toggled → %s",
                     s_state.light_living_on ? "ON" : "OFF");
        } else {
            snprintf(buf, sizeof(buf),
                     "error: unknown action '%s' for light_living. "
                     "Valid: on, off, toggle", action);
        }

    /* ================================================================
     *  Bedroom light
     * ================================================================ */
    } else if (strcmp(device, "light_bedroom") == 0) {

        if (strcmp(action, "on") == 0) {
            smart_home_set_light_bedroom(true);
            snprintf(buf, sizeof(buf), "Bedroom light is now ON");
        } else if (strcmp(action, "off") == 0) {
            smart_home_set_light_bedroom(false);
            snprintf(buf, sizeof(buf), "Bedroom light is now OFF");
        } else if (strcmp(action, "toggle") == 0) {
            __toggle_light_bedroom();
            snprintf(buf, sizeof(buf), "Bedroom light toggled → %s",
                     s_state.light_bedroom_on ? "ON" : "OFF");
        } else {
            snprintf(buf, sizeof(buf),
                     "error: unknown action '%s' for light_bedroom. "
                     "Valid: on, off, toggle", action);
        }

    /* ================================================================
     *  Color bulb
     * ================================================================ */
    } else if (strcmp(device, "color_bulb") == 0) {

        if (strcmp(action, "on") == 0) {
            smart_home_set_color_bulb(true);
            snprintf(buf, sizeof(buf),
                     "Color bulb is now ON (R:%d G:%d B:%d)",
                     s_state.color_r, s_state.color_g, s_state.color_b);
        } else if (strcmp(action, "off") == 0) {
            smart_home_set_color_bulb(false);
            snprintf(buf, sizeof(buf), "Color bulb is now OFF");
        } else if (strcmp(action, "toggle") == 0) {
            __toggle_color_bulb();
            snprintf(buf, sizeof(buf), "Color bulb toggled → %s",
                     s_state.color_bulb_on ? "ON" : "OFF");
        } else if (strcmp(action, "set_color") == 0) {
            if (!value) {
                snprintf(buf, sizeof(buf),
                         "error: 'set_color' requires a 'value' like \"255,147,41\"");
            } else {
                uint8_t r, g, b;
                if (__parse_rgb(value, &r, &g, &b)) {
                    smart_home_set_color_bulb_rgb(r, g, b);
                    snprintf(buf, sizeof(buf),
                             "Color bulb set to (R:%d G:%d B:%d)", r, g, b);
                } else {
                    snprintf(buf, sizeof(buf),
                             "error: cannot parse color value '%s'. "
                             "Expected format: \"R,G,B\" e.g. \"255,147,41\"",
                             value);
                }
            }
        } else {
            snprintf(buf, sizeof(buf),
                     "error: unknown action '%s' for color_bulb. "
                     "Valid: on, off, toggle, set_color", action);
        }

    /* ================================================================
     *  Curtain
     * ================================================================ */
    } else if (strcmp(device, "curtain") == 0) {

        if (strcmp(action, "open") == 0) {
            smart_home_set_curtain_angle(CURTAIN_ANGLE_OPEN);
            snprintf(buf, sizeof(buf), "Curtain is now OPEN (180°)");
        } else if (strcmp(action, "close") == 0) {
            smart_home_set_curtain_angle(CURTAIN_ANGLE_CLOSE);
            snprintf(buf, sizeof(buf), "Curtain is now CLOSED (0°)");
        } else if (strcmp(action, "set_angle") == 0) {
            if (!value) {
                snprintf(buf, sizeof(buf),
                         "error: 'set_angle' requires a 'value' like \"90\"");
            } else {
                int angle = atoi(value);
                if (angle < 0)   angle = 0;
                if (angle > 180) angle = 180;
                smart_home_set_curtain_angle(angle);
                snprintf(buf, sizeof(buf),
                         "Curtain set to %d°", angle);
            }
        } else {
            snprintf(buf, sizeof(buf),
                     "error: unknown action '%s' for curtain. "
                     "Valid: open, close, set_angle", action);
        }

    /* ================================================================
     *  Doorbell
     * ================================================================ */
    } else if (strcmp(device, "doorbell") == 0) {

        if (strcmp(action, "ring") == 0) {
            smart_home_set_doorbell(true);
            snprintf(buf, sizeof(buf), "Doorbell is RINGING 🛎️");
        } else if (strcmp(action, "stop") == 0) {
            smart_home_set_doorbell(false);
            snprintf(buf, sizeof(buf), "Doorbell stopped");
        } else {
            snprintf(buf, sizeof(buf),
                     "error: unknown action '%s' for doorbell. "
                     "Valid: ring, stop", action);
        }

    /* ================================================================
     *  Unknown device
     * ================================================================ */
    } else {
        snprintf(buf, sizeof(buf),
                 "error: unknown device '%s'. "
                 "Valid devices: light_living, light_bedroom, "
                 "color_bulb, curtain, doorbell",
                 device);
    }

    ai_mcp_return_value_set_str(ret_val, buf);

    /* Notify DP report hook on every successful device operation */
    if (strncmp(buf, "error:", 6) != 0 && device && action) {
        SMART_HOME_DEV_E dev;
        if (strcmp(device, "light_living") == 0) {
            dev = SMART_HOME_DEV_LIGHT_LIVING;
        } else if (strcmp(device, "light_bedroom") == 0) {
            dev = SMART_HOME_DEV_LIGHT_BEDROOM;
        } else if (strcmp(device, "color_bulb") == 0) {
            dev = (action && strcmp(action, "set_color") == 0)
                      ? SMART_HOME_DEV_COLOR_BULB_RGB
                      : SMART_HOME_DEV_COLOR_BULB;
        } else if (strcmp(device, "curtain") == 0) {
            dev = SMART_HOME_DEV_CURTAIN;
        } else if (strcmp(device, "doorbell") == 0) {
            dev = SMART_HOME_DEV_DOORBELL;
        } else {
            dev = SMART_HOME_DEV_LIGHT_LIVING; /* unreachable */
        }
        smart_home_on_device_changed(dev);
    }

#if defined(ENABLE_CHAT_DISPLAY2) && (ENABLE_CHAT_DISPLAY2 == 1)
    if (device && action && strncmp(buf, "error:", 6) != 0) {
        const char *emotion = "HAPPY";
        if (strcmp(device, "doorbell") == 0 && strcmp(action, "ring") == 0) {
            emotion = "SURPRISE";
        }
        app_display_send_msg(TY_DISPLAY_TP_EMOTION,
                             (uint8_t *)emotion, (int)strlen(emotion) + 1);
        PR_NOTICE("[SMART_HOME] emotion: %s", emotion);
    }
#endif

    return OPRT_OK;
}

/**
 * @brief smart_home_status tool callback
 *
 * Returns a human-readable summary of all device states.
 */
static OPERATE_RET __tool_smart_home_status(const MCP_PROPERTY_LIST_T *properties,
                                             MCP_RETURN_VALUE_T *ret_val,
                                             void *user_data)
{
    char buf[RESULT_BUF];

    PR_NOTICE("[SMART_HOME] status query");

    snprintf(buf, sizeof(buf),
             "Living room light: %s | "
             "Bedroom light: %s | "
             "Color bulb: %s (R:%d G:%d B:%d) | "
             "Curtain: %d° | "
             "Doorbell: %s",
             s_state.light_living_on  ? "ON" : "OFF",
             s_state.light_bedroom_on ? "ON" : "OFF",
             s_state.color_bulb_on    ? "ON" : "OFF",
             s_state.color_r, s_state.color_g, s_state.color_b,
             s_state.curtain_angle,
             s_state.doorbell_ringing ? "RINGING" : "OFF");

    ai_mcp_return_value_set_str(ret_val, buf);
    return OPRT_OK;
}

/* ================================================================
 *  State snapshot (for tuya_main DP sync)
 * ================================================================ */

void smart_home_get_state(SMART_HOME_STATE_T *out)
{
    if (out) {
        *out = s_state;
    }
}

/* ================================================================
 *  Tool registration
 * ================================================================ */

/**
 * @brief Register all smart home MCP tools
 * @return OPRT_OK on success, error code on failure
 * @note Must be called after ai_mcp_server_init().
 */
OPERATE_RET tool_smart_home_register(void)
{
    OPERATE_RET rt = OPRT_OK;

    /* smart_home_control */
    TUYA_CALL_ERR_RETURN(
        AI_MCP_TOOL_ADD(
            "smart_home_control",
            "Control a simulated smart home device on the breadboard.\n"
            "Devices:\n"
            "  light_living  — Living room light (yellow LED on P16)\n"
            "  light_bedroom — Bedroom light (blue LED on P14)\n"
            "  color_bulb    — RGB color bulb (3-ch PWM on P24/P25/P8)\n"
            "  curtain       — Motorized curtain (servo SG90 on P32)\n"
            "  doorbell      — Doorbell buzzer (PWM on P19)\n"
            "Actions per device:\n"
            "  light_living / light_bedroom : on, off, toggle\n"
            "  color_bulb : on, off, toggle, set_color (value=\"R,G,B\")\n"
            "  curtain    : open, close, set_angle (value=\"0-180\")\n"
            "  doorbell   : ring, stop",
            __tool_smart_home_control, NULL,
            MCP_PROP_STR("device", "Device name: light_living, light_bedroom, "
                                   "color_bulb, curtain, doorbell"),
            MCP_PROP_STR("action", "Action to perform: on, off, toggle, "
                                   "set_color, open, close, set_angle, ring, stop"),
            MCP_PROP_STR("value", "Optional parameter value "
                                  "(e.g. \"255,147,41\" for set_color, "
                                  "\"90\" for set_angle)")
        )
    );

    /* smart_home_status */
    TUYA_CALL_ERR_RETURN(
        AI_MCP_TOOL_ADD(
            "smart_home_status",
            "Query the current state of all simulated smart home devices. "
            "Returns ON/OFF status for each light, RGB values for the color bulb, "
            "angle for the curtain, and ringing status for the doorbell.",
            __tool_smart_home_status, NULL
        )
    );

    PR_DEBUG("[SMART_HOME] Tools registered: smart_home_control, smart_home_status");
    return rt;
}
