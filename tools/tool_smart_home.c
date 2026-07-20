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
#include "tal_mutex.h"
#include "tkl_gpio.h"
#include "tkl_pwm.h"

#if defined(SMART_HOME_BACKEND_UDP) && (SMART_HOME_BACKEND_UDP == 1)
#include "smart_home_protocol.h"
#include "smart_home_transport_udp.h"
#endif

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

/* Air-conditioner fan. UDP is the normal backend; P32 PWM is a fallback. */
#define PWM_PORT_AIR_CONDITIONER       2
#define AIR_CONDITIONER_PWM_HZ     20000
#define AIR_CONDITIONER_DEFAULT_SPEED 60

/* ================================================================
 *  Device state (struct defined in tool_smart_home.h)
 * ================================================================ */

static SMART_HOME_STATE_T s_state = {0};

/* Mutex for s_state — accessed from both MCP tool handler and DP report
 * (MQTT callback) threads.  Created in tool_smart_home_register(). */
static MUTEX_HANDLE        s_state_mutex   = NULL;

/* PWM init tracking: avoid re-initializing already-running channels.
 * tkl_pwm_init() may fail if called on a channel that's already active. */
static bool s_pwm_initialized[12] = {false};  /* T5 has up to 12 PWM ports */

/* GPIO init tracking: __gpio_write calls tkl_gpio_init every time without
 * checking whether the pin is already configured.  Re-initialising a pin
 * that is already set up is redundant (and may fail on some platforms). */
#define GPIO_TRACK_MAX  48
static bool s_gpio_initialized[GPIO_TRACK_MAX] = {false};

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
 *
 * Only calls tkl_gpio_init on the first use of each pin; subsequent calls
 * skip init and just write the new level.  This avoids redundant hardware
 * re-configuration and matches the guard pattern used by __pwm_init_and_start.
 */
static OPERATE_RET __gpio_write(int pin, bool high)
{
    if (pin < 0 || pin >= GPIO_TRACK_MAX) {
        PR_ERR("[SMART_HOME] gpio pin %d out of range (max %d)", pin, GPIO_TRACK_MAX - 1);
        return OPRT_INVALID_PARM;
    }

    if (!s_gpio_initialized[pin]) {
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
        s_gpio_initialized[pin] = true;
    }

    OPERATE_RET rt = tkl_gpio_write((TUYA_GPIO_NUM_E)pin,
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
 * @brief Check whether a PWM port number is valid (0–11).
 */
static bool __pwm_port_valid(int port)
{
    if (port < 0 || port >= (int)(sizeof(s_pwm_initialized) / sizeof(s_pwm_initialized[0]))) {
        PR_ERR("[SMART_HOME] pwm port %d out of range (max %d)",
               port, (int)(sizeof(s_pwm_initialized) / sizeof(s_pwm_initialized[0])) - 1);
        return false;
    }
    return true;
}

/**
 * @brief Initialise a PWM channel with given frequency and duty,
 *        then start output.  Skips tkl_pwm_init() if the port
 *        was already initialized (avoids driver errors on re-init).
 *
 * @param port     PWM port number (0–11 on T5)
 * @param freq_hz  Frequency in Hz
 * @param duty     Duty cycle (0–10000)
 * @return OPRT_OK on success
 */
static OPERATE_RET __attribute__((unused)) __pwm_init_and_start(int port, uint32_t freq_hz, uint32_t duty)
{
    OPERATE_RET rt = OPRT_OK;

    if (!__pwm_port_valid(port)) {
        return OPRT_INVALID_PARM;
    }

    if (!s_pwm_initialized[port]) {
        TUYA_PWM_BASE_CFG_T cfg = {
            .duty       = duty,
            .cycle      = PWM_CYCLE,
            .frequency  = freq_hz,
            .polarity   = TUYA_PWM_POSITIVE,
            .count_mode = TUYA_PWM_CNT_UP,
        };

        rt = tkl_pwm_init((TUYA_PWM_NUM_E)port, &cfg);
        if (rt != OPRT_OK) {
            PR_ERR("[SMART_HOME] pwm_init port %d failed, code %d", port, rt);
            return rt;
        }
        s_pwm_initialized[port] = true;
    } else {
        /* Already running — just update duty for the new value */
        rt = tkl_pwm_duty_set((TUYA_PWM_NUM_E)port, duty);
        if (rt != OPRT_OK) {
            PR_ERR("[SMART_HOME] pwm_duty_set port %d failed, code %d", port, rt);
            return rt;
        }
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
static OPERATE_RET __attribute__((unused)) __pwm_update_duty(int port, uint32_t duty)
{
    if (!__pwm_port_valid(port)) {
        return OPRT_INVALID_PARM;
    }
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
    if (!__pwm_port_valid(port)) {
        return;
    }
    tkl_pwm_stop((TUYA_PWM_NUM_E)port);
    tkl_pwm_deinit((TUYA_PWM_NUM_E)port);
    s_pwm_initialized[port] = false;
}

/**
 * @brief Force a former PWM pin back to push-pull GPIO output.
 *
 * A 0% PWM duty is not used as the final OFF state: on T5 a stopped or
 * reconfigured PWM channel can leave its pin at the last driven level.
 * Reinitialising the pin as GPIO guarantees a stable inactive LOW level.
 */
static OPERATE_RET __pwm_pin_force_low(int pin)
{
    if (pin < 0 || pin >= GPIO_TRACK_MAX) {
        return OPRT_INVALID_PARM;
    }

    /* PWM init changes the pin mux, so the GPIO init cache is no longer valid. */
    (void)tkl_gpio_deinit((TUYA_GPIO_NUM_E)pin);
    s_gpio_initialized[pin] = false;
    return __gpio_write(pin, false);
}

/**
 * @brief Completely disable the RGB output and force all three pins LOW.
 */
static OPERATE_RET __attribute__((unused)) __color_bulb_hw_off(void)
{
    OPERATE_RET first_err = OPRT_OK;
    OPERATE_RET rt;

    __pwm_stop(PWM_PORT_COLOR_R);
    __pwm_stop(PWM_PORT_COLOR_G);
    __pwm_stop(PWM_PORT_COLOR_B);

    rt = __pwm_pin_force_low(PIN_COLOR_BULB_R);
    if (rt != OPRT_OK && first_err == OPRT_OK) first_err = rt;
    rt = __pwm_pin_force_low(PIN_COLOR_BULB_G);
    if (rt != OPRT_OK && first_err == OPRT_OK) first_err = rt;
    rt = __pwm_pin_force_low(PIN_COLOR_BULB_B);
    if (rt != OPRT_OK && first_err == OPRT_OK) first_err = rt;

    if (first_err != OPRT_OK) {
        PR_ERR("[SMART_HOME] color_bulb: force-off failed (rt=%d)", first_err);
    }
    return first_err;
}

/* ================================================================
 *  Device control functions
 * ================================================================ */

/* --- Living room light (GPIO P16) --- */

OPERATE_RET smart_home_set_light_living(bool on)
{
    PR_NOTICE("[SMART_HOME] light_living → %s", on ? "ON" : "OFF");
#if defined(SMART_HOME_BACKEND_UDP) && (SMART_HOME_BACKEND_UDP == 1)
    OPERATE_RET rt = smart_home_udp_command(HOME_DEVICE_LIGHT_LIVING,
                                             on ? HOME_ACTION_ON : HOME_ACTION_OFF,
                                             0, NULL, NULL);
#else
    OPERATE_RET rt = __gpio_write(PIN_LIGHT_LIVING, on);
#endif
    if (rt != OPRT_OK) {
        PR_ERR("[SMART_HOME] light_living: gpio write failed (rt=%d)", rt);
        return rt;
    }
    if (s_state_mutex) tal_mutex_lock(s_state_mutex);
    s_state.light_living_on = on;
    if (s_state_mutex) tal_mutex_unlock(s_state_mutex);
    return OPRT_OK;
}

static OPERATE_RET __toggle_light_living(void)
{
    bool was_on;
    if (s_state_mutex) tal_mutex_lock(s_state_mutex);
    was_on = s_state.light_living_on;
    if (s_state_mutex) tal_mutex_unlock(s_state_mutex);
    return smart_home_set_light_living(!was_on);
}

/* --- Bedroom light (GPIO P14) --- */

OPERATE_RET smart_home_set_light_bedroom(bool on)
{
    PR_NOTICE("[SMART_HOME] light_bedroom → %s", on ? "ON" : "OFF");
#if defined(SMART_HOME_BACKEND_UDP) && (SMART_HOME_BACKEND_UDP == 1)
    OPERATE_RET rt = smart_home_udp_command(HOME_DEVICE_LIGHT_BEDROOM,
                                             on ? HOME_ACTION_ON : HOME_ACTION_OFF,
                                             0, NULL, NULL);
#else
    OPERATE_RET rt = __gpio_write(PIN_LIGHT_BEDROOM, on);
#endif
    if (rt != OPRT_OK) {
        PR_ERR("[SMART_HOME] light_bedroom: gpio write failed (rt=%d)", rt);
        return rt;
    }
    if (s_state_mutex) tal_mutex_lock(s_state_mutex);
    s_state.light_bedroom_on = on;
    if (s_state_mutex) tal_mutex_unlock(s_state_mutex);
    return OPRT_OK;
}

static OPERATE_RET __toggle_light_bedroom(void)
{
    bool was_on;
    if (s_state_mutex) tal_mutex_lock(s_state_mutex);
    was_on = s_state.light_bedroom_on;
    if (s_state_mutex) tal_mutex_unlock(s_state_mutex);
    return smart_home_set_light_bedroom(!was_on);
}

/* --- Color bulb (3-channel PWM) --- */

OPERATE_RET smart_home_set_color_bulb_rgb(uint8_t r, uint8_t g, uint8_t b)
{
#if defined(SMART_HOME_BACKEND_UDP) && (SMART_HOME_BACKEND_UDP == 1)
    OPERATE_RET rt = smart_home_udp_command(HOME_DEVICE_COLOR_BULB,
                                             HOME_ACTION_SET_COLOR,
                                             home_proto_pack_rgb(r, g, b),
                                             NULL, NULL);
    if (rt != OPRT_OK) {
        PR_ERR("[SMART_HOME] color_bulb: wireless control failed (rt=%d)", rt);
        return rt;
    }

    if (s_state_mutex) tal_mutex_lock(s_state_mutex);
    if (r != 0 || g != 0 || b != 0) {
        s_state.color_r = r;
        s_state.color_g = g;
        s_state.color_b = b;
    }
    s_state.color_bulb_on = (r > 0 || g > 0 || b > 0);
    if (s_state_mutex) tal_mutex_unlock(s_state_mutex);
    return OPRT_OK;
#else
    /* Treat black as a real hardware shutdown.  Merely setting all PWM duties
     * to zero can leave one T5 PWM output at its previous active level. */
    if (r == 0 && g == 0 && b == 0) {
        OPERATE_RET rt = __color_bulb_hw_off();
        if (rt != OPRT_OK) return rt;

        if (s_state_mutex) tal_mutex_lock(s_state_mutex);
        s_state.color_bulb_on = false;
        if (s_state_mutex) tal_mutex_unlock(s_state_mutex);
        return OPRT_OK;
    }

    uint32_t duty_r = (uint32_t)r * PWM_CYCLE / 255;
    uint32_t duty_g = (uint32_t)g * PWM_CYCLE / 255;
    uint32_t duty_b = (uint32_t)b * PWM_CYCLE / 255;

    PR_NOTICE("[SMART_HOME] color_bulb → R=%d G=%d B=%d  (duty: %d/%d/%d)",
              r, g, b, duty_r, duty_g, duty_b);

    OPERATE_RET rt;

    /* Init + start all three channels at 1000 Hz */
    rt = __pwm_init_and_start(PWM_PORT_COLOR_R, 1000, duty_r);
    if (rt != OPRT_OK) return rt;
    rt = __pwm_init_and_start(PWM_PORT_COLOR_G, 1000, duty_g);
    if (rt != OPRT_OK) return rt;
    rt = __pwm_init_and_start(PWM_PORT_COLOR_B, 1000, duty_b);
    if (rt != OPRT_OK) return rt;

    /* Update duties (no-op for first call since init already set them,
     * but ensures consistency when channels were already running). */
    __pwm_update_duty(PWM_PORT_COLOR_R, duty_r);
    __pwm_update_duty(PWM_PORT_COLOR_G, duty_g);
    __pwm_update_duty(PWM_PORT_COLOR_B, duty_b);

    if (s_state_mutex) tal_mutex_lock(s_state_mutex);
    s_state.color_r = r;
    s_state.color_g = g;
    s_state.color_b = b;
    s_state.color_bulb_on = (r > 0 || g > 0 || b > 0);
    if (s_state_mutex) tal_mutex_unlock(s_state_mutex);
    return OPRT_OK;
#endif
}

OPERATE_RET smart_home_set_color_bulb(bool on)
{
    if (on) {
        /* Restore last known color, or default warm white */
        uint8_t r, g, b;
        if (s_state_mutex) tal_mutex_lock(s_state_mutex);
        r = s_state.color_r > 0 ? s_state.color_r : 255;
        g = s_state.color_g > 0 ? s_state.color_g : 255;
        b = s_state.color_b > 0 ? s_state.color_b : 255;
        if (s_state_mutex) tal_mutex_unlock(s_state_mutex);
        return smart_home_set_color_bulb_rgb(r, g, b);
    } else {
        /* Keep the last RGB values so a later ON restores the same colour. */
        return smart_home_set_color_bulb_rgb(0, 0, 0);
    }
}

static OPERATE_RET __toggle_color_bulb(void)
{
    bool was_on;
    if (s_state_mutex) tal_mutex_lock(s_state_mutex);
    was_on = s_state.color_bulb_on;
    if (s_state_mutex) tal_mutex_unlock(s_state_mutex);
    return smart_home_set_color_bulb(!was_on);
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
        char *endptr = NULL;
        long v = strtol(token, &endptr, 10);
        /* Reject if nothing was parsed, or trailing non-digit chars present */
        if (endptr == token || *endptr != '\0') {
            return false;
        }
        vals[i++] = (int)v;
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

OPERATE_RET smart_home_set_curtain_angle(int angle)
{
    if (angle < 0)   angle = 0;
    if (angle > 180) angle = 180;

    int duty = SERVO_DUTY_MIN +
               angle * (SERVO_DUTY_MAX - SERVO_DUTY_MIN) / 180;

    PR_NOTICE("[SMART_HOME] curtain → %d°  (duty=%d)", angle, duty);

#if defined(SMART_HOME_BACKEND_UDP) && (SMART_HOME_BACKEND_UDP == 1)
    OPERATE_RET rt = smart_home_udp_command(HOME_DEVICE_CURTAIN,
                                             HOME_ACTION_SET_ANGLE,
                                             (uint32_t)angle, NULL, NULL);
#else
    OPERATE_RET rt = __pwm_init_and_start(PWM_PORT_CURTAIN, SERVO_FREQ_HZ, (uint32_t)duty);
#endif
    if (rt != OPRT_OK) {
        PR_ERR("[SMART_HOME] curtain: pwm init failed (rt=%d)", rt);
        return rt;
    }
#if !defined(SMART_HOME_BACKEND_UDP) || (SMART_HOME_BACKEND_UDP != 1)
    __pwm_update_duty(PWM_PORT_CURTAIN, (uint32_t)duty);
#endif

    if (s_state_mutex) tal_mutex_lock(s_state_mutex);
    s_state.curtain_angle = (uint8_t)angle;
    if (s_state_mutex) tal_mutex_unlock(s_state_mutex);
    return OPRT_OK;
}

/* --- Air-conditioner (DC motor fan, 0-100% PWM) --- */

OPERATE_RET smart_home_set_air_conditioner_speed(int speed_percent)
{
    if (speed_percent < 0) speed_percent = 0;
    if (speed_percent > 100) speed_percent = 100;

    PR_NOTICE("[SMART_HOME] air conditioner fan -> %d%%", speed_percent);

#if defined(SMART_HOME_BACKEND_UDP) && (SMART_HOME_BACKEND_UDP == 1)
    OPERATE_RET rt = smart_home_udp_command(HOME_DEVICE_AIR_CONDITIONER,
                                             HOME_ACTION_SET_SPEED,
                                             (uint32_t)speed_percent, NULL, NULL);
#else
    OPERATE_RET rt = OPRT_OK;
    if (speed_percent == 0) {
        __pwm_stop(PWM_PORT_AIR_CONDITIONER);
    } else {
        uint32_t duty = (uint32_t)speed_percent * PWM_CYCLE / 100u;
        rt = __pwm_init_and_start(PWM_PORT_AIR_CONDITIONER,
                                  AIR_CONDITIONER_PWM_HZ, duty);
        if (rt == OPRT_OK) __pwm_update_duty(PWM_PORT_AIR_CONDITIONER, duty);
    }
#endif
    if (rt != OPRT_OK) {
        PR_ERR("[SMART_HOME] air conditioner motor failed (rt=%d)", rt);
        return rt;
    }

    if (s_state_mutex) tal_mutex_lock(s_state_mutex);
    s_state.air_conditioner_on = (speed_percent > 0);
    s_state.air_conditioner_speed = (uint8_t)speed_percent;
    if (s_state_mutex) tal_mutex_unlock(s_state_mutex);
    return OPRT_OK;
}

OPERATE_RET smart_home_set_air_conditioner(bool on)
{
    int speed = 0;
    if (on) {
        if (s_state_mutex) tal_mutex_lock(s_state_mutex);
        speed = s_state.air_conditioner_speed;
        if (s_state_mutex) tal_mutex_unlock(s_state_mutex);
        if (speed <= 0) speed = AIR_CONDITIONER_DEFAULT_SPEED;
    }
    return smart_home_set_air_conditioner_speed(speed);
}

/* --- Doorbell (buzzer PWM) --- */

OPERATE_RET smart_home_set_doorbell(bool on)
{
#if defined(SMART_HOME_BACKEND_UDP) && (SMART_HOME_BACKEND_UDP == 1)
    OPERATE_RET rt = smart_home_udp_command(HOME_DEVICE_DOORBELL,
                                             on ? HOME_ACTION_RING : HOME_ACTION_STOP,
                                             0, NULL, NULL);
    if (rt != OPRT_OK) {
        PR_ERR("[SMART_HOME] doorbell is not installed on the wireless receiver (rt=%d)", rt);
        return rt;
    }
    if (s_state_mutex) tal_mutex_lock(s_state_mutex);
    s_state.doorbell_ringing = on;
    if (s_state_mutex) tal_mutex_unlock(s_state_mutex);
    return OPRT_OK;
#else
    PR_NOTICE("[SMART_HOME] doorbell → %s", on ? "RINGING" : "OFF");

    if (on) {
        /* 50% duty at 2000 Hz */
        OPERATE_RET rt = __pwm_init_and_start(PWM_PORT_DOORBELL, DOORBELL_FREQ_HZ, PWM_CYCLE / 2);
        if (rt != OPRT_OK) {
            PR_ERR("[SMART_HOME] doorbell: pwm init failed (rt=%d)", rt);
            return rt;
        }
        if (s_state_mutex) tal_mutex_lock(s_state_mutex);
        s_state.doorbell_ringing = true;
        if (s_state_mutex) tal_mutex_unlock(s_state_mutex);
    } else {
        __pwm_stop(PWM_PORT_DOORBELL);
        if (s_state_mutex) tal_mutex_lock(s_state_mutex);
        s_state.doorbell_ringing = false;
        if (s_state_mutex) tal_mutex_unlock(s_state_mutex);
    }
    return OPRT_OK;
#endif
}

/* ================================================================
 *  MCP tool callbacks
 * ================================================================ */

#if defined(SMART_HOME_BACKEND_UDP) && (SMART_HOME_BACKEND_UDP == 1)
static void __sync_wireless_state(void)
{
    uint32_t value;
    bool any_success = false;

    if (smart_home_udp_query(HOME_DEVICE_LIGHT_LIVING, &value) == OPRT_OK) {
        if (s_state_mutex) tal_mutex_lock(s_state_mutex);
        s_state.light_living_on = (value != 0);
        if (s_state_mutex) tal_mutex_unlock(s_state_mutex);
        any_success = true;
    }
    if (smart_home_udp_query(HOME_DEVICE_LIGHT_BEDROOM, &value) == OPRT_OK) {
        if (s_state_mutex) tal_mutex_lock(s_state_mutex);
        s_state.light_bedroom_on = (value != 0);
        if (s_state_mutex) tal_mutex_unlock(s_state_mutex);
        any_success = true;
    }
    if (smart_home_udp_query(HOME_DEVICE_COLOR_BULB, &value) == OPRT_OK) {
        uint8_t r, g, b;
        home_proto_unpack_rgb(value, &r, &g, &b);
        if (s_state_mutex) tal_mutex_lock(s_state_mutex);
        s_state.color_bulb_on = (r != 0 || g != 0 || b != 0);
        if (s_state.color_bulb_on) {
            s_state.color_r = r;
            s_state.color_g = g;
            s_state.color_b = b;
        }
        if (s_state_mutex) tal_mutex_unlock(s_state_mutex);
        any_success = true;
    }
    if (smart_home_udp_query(HOME_DEVICE_AIR_CONDITIONER, &value) == OPRT_OK) {
        if (value > 100u) value = 100u;
        if (s_state_mutex) tal_mutex_lock(s_state_mutex);
        s_state.air_conditioner_on = (value != 0u);
        s_state.air_conditioner_speed = (uint8_t)value;
        if (s_state_mutex) tal_mutex_unlock(s_state_mutex);
        any_success = true;
    }

    if (!any_success) {
        PR_WARN("[SMART_HOME] wireless state sync failed; returning cached state");
    }
}
#endif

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
    OPERATE_RET hw_rt;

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
            hw_rt = smart_home_set_light_living(true);
            snprintf(buf, sizeof(buf),
                     (hw_rt == OPRT_OK) ? "Living room light is now ON"
                     : "error: living room light gpio failed (rt=%d)", hw_rt);
        } else if (strcmp(action, "off") == 0) {
            hw_rt = smart_home_set_light_living(false);
            snprintf(buf, sizeof(buf),
                     (hw_rt == OPRT_OK) ? "Living room light is now OFF"
                     : "error: living room light gpio failed (rt=%d)", hw_rt);
        } else if (strcmp(action, "toggle") == 0) {
            hw_rt = __toggle_light_living();
            if (hw_rt == OPRT_OK) {
                snprintf(buf, sizeof(buf), "Living room light toggled → %s",
                         s_state.light_living_on ? "ON" : "OFF");
            } else {
                snprintf(buf, sizeof(buf),
                         "error: living room light toggle failed (rt=%d)", hw_rt);
            }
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
            hw_rt = smart_home_set_light_bedroom(true);
            snprintf(buf, sizeof(buf),
                     (hw_rt == OPRT_OK) ? "Bedroom light is now ON"
                     : "error: bedroom light gpio failed (rt=%d)", hw_rt);
        } else if (strcmp(action, "off") == 0) {
            hw_rt = smart_home_set_light_bedroom(false);
            snprintf(buf, sizeof(buf),
                     (hw_rt == OPRT_OK) ? "Bedroom light is now OFF"
                     : "error: bedroom light gpio failed (rt=%d)", hw_rt);
        } else if (strcmp(action, "toggle") == 0) {
            hw_rt = __toggle_light_bedroom();
            if (hw_rt == OPRT_OK) {
                snprintf(buf, sizeof(buf), "Bedroom light toggled → %s",
                         s_state.light_bedroom_on ? "ON" : "OFF");
            } else {
                snprintf(buf, sizeof(buf),
                         "error: bedroom light toggle failed (rt=%d)", hw_rt);
            }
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
            hw_rt = smart_home_set_color_bulb(true);
            snprintf(buf, sizeof(buf),
                     (hw_rt == OPRT_OK)
                         ? "Color bulb is now ON (R:%d G:%d B:%d)"
                         : "error: color bulb on failed (rt=%d)",
                     s_state.color_r, s_state.color_g, s_state.color_b,
                     hw_rt);
        } else if (strcmp(action, "off") == 0) {
            hw_rt = smart_home_set_color_bulb(false);
            snprintf(buf, sizeof(buf),
                     (hw_rt == OPRT_OK) ? "Color bulb is now OFF"
                     : "error: color bulb off failed (rt=%d)", hw_rt);
        } else if (strcmp(action, "toggle") == 0) {
            hw_rt = __toggle_color_bulb();
            if (hw_rt == OPRT_OK) {
                snprintf(buf, sizeof(buf), "Color bulb toggled → %s",
                         s_state.color_bulb_on ? "ON" : "OFF");
            } else {
                snprintf(buf, sizeof(buf),
                         "error: color bulb toggle failed (rt=%d)", hw_rt);
            }
        } else if (strcmp(action, "set_color") == 0) {
            if (!value) {
                snprintf(buf, sizeof(buf),
                         "error: 'set_color' requires a 'value' like \"255,147,41\"");
            } else {
                uint8_t r, g, b;
                if (__parse_rgb(value, &r, &g, &b)) {
                    hw_rt = smart_home_set_color_bulb_rgb(r, g, b);
                    snprintf(buf, sizeof(buf),
                             (hw_rt == OPRT_OK)
                                 ? "Color bulb set to (R:%d G:%d B:%d)"
                                 : "error: color bulb set_color failed (rt=%d)",
                             r, g, b, hw_rt);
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
     *  Air conditioner (DC motor fan)
     * ================================================================ */
    } else if (strcmp(device, "air_conditioner") == 0) {

        if (strcmp(action, "on") == 0) {
            hw_rt = smart_home_set_air_conditioner(true);
            snprintf(buf, sizeof(buf),
                     (hw_rt == OPRT_OK) ? "Air conditioner is now ON at %d%% fan speed"
                     : "error: air conditioner on failed (rt=%d)",
                     s_state.air_conditioner_speed, hw_rt);
        } else if (strcmp(action, "off") == 0) {
            hw_rt = smart_home_set_air_conditioner(false);
            snprintf(buf, sizeof(buf),
                     (hw_rt == OPRT_OK) ? "Air conditioner is now OFF"
                     : "error: air conditioner off failed (rt=%d)", hw_rt);
        } else if (strcmp(action, "set_speed") == 0) {
            if (!value) {
                snprintf(buf, sizeof(buf),
                         "error: 'set_speed' requires a value from 0 to 100");
            } else {
                char *endptr = NULL;
                long speed = strtol(value, &endptr, 10);
                if (endptr == value || *endptr != '\0' || speed < 0 || speed > 100) {
                    snprintf(buf, sizeof(buf),
                             "error: invalid fan speed '%s'. Expected integer 0-100", value);
                } else {
                    hw_rt = smart_home_set_air_conditioner_speed((int)speed);
                    snprintf(buf, sizeof(buf),
                             (hw_rt == OPRT_OK) ? "Air conditioner fan speed set to %d%%"
                             : "error: air conditioner set_speed failed (rt=%d)",
                             (int)speed, hw_rt);
                }
            }
        } else {
            snprintf(buf, sizeof(buf),
                     "error: unknown action '%s' for air_conditioner. "
                     "Valid: on, off, set_speed", action);
        }

    /* Legacy curtain command kept temporarily for old scheduled tasks. */
    } else if (strcmp(device, "curtain") == 0) {

        if (strcmp(action, "open") == 0) {
            hw_rt = smart_home_set_curtain_angle(CURTAIN_ANGLE_OPEN);
            snprintf(buf, sizeof(buf),
                     (hw_rt == OPRT_OK) ? "Curtain is now OPEN (180°)"
                     : "error: curtain open failed (rt=%d)", hw_rt);
        } else if (strcmp(action, "close") == 0) {
            hw_rt = smart_home_set_curtain_angle(CURTAIN_ANGLE_CLOSE);
            snprintf(buf, sizeof(buf),
                     (hw_rt == OPRT_OK) ? "Curtain is now CLOSED (0°)"
                     : "error: curtain close failed (rt=%d)", hw_rt);
        } else if (strcmp(action, "set_angle") == 0) {
            if (!value) {
                snprintf(buf, sizeof(buf),
                         "error: 'set_angle' requires a 'value' like \"90\"");
            } else {
                char *endptr = NULL;
                long angle = strtol(value, &endptr, 10);
                if (endptr == value || *endptr != '\0') {
                    snprintf(buf, sizeof(buf),
                             "error: cannot parse angle '%s'. Expected integer 0-180", value);
                } else {
                    if (angle < 0)   angle = 0;
                    if (angle > 180) angle = 180;
                    hw_rt = smart_home_set_curtain_angle((int)angle);
                    snprintf(buf, sizeof(buf),
                             (hw_rt == OPRT_OK) ? "Curtain set to %d°"
                             : "error: curtain set_angle failed (rt=%d)",
                             (int)angle, hw_rt);
                }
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
            hw_rt = smart_home_set_doorbell(true);
            snprintf(buf, sizeof(buf),
                     (hw_rt == OPRT_OK) ? "Doorbell is RINGING 🛎️"
                     : "error: doorbell ring failed (rt=%d)", hw_rt);
        } else if (strcmp(action, "stop") == 0) {
            hw_rt = smart_home_set_doorbell(false);
            snprintf(buf, sizeof(buf),
                     (hw_rt == OPRT_OK) ? "Doorbell stopped"
                     : "error: doorbell stop failed (rt=%d)", hw_rt);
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
                 "color_bulb, air_conditioner, doorbell",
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
        } else if (strcmp(device, "air_conditioner") == 0) {
            dev = SMART_HOME_DEV_AIR_CONDITIONER;
        } else if (strcmp(device, "curtain") == 0) {
            dev = SMART_HOME_DEV_AIR_CONDITIONER;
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
    bool light_living_on, light_bedroom_on, color_bulb_on;
    bool air_conditioner_on;
    bool doorbell_ringing;
    uint8_t color_r, color_g, color_b, air_conditioner_speed;

    PR_NOTICE("[SMART_HOME] status query");

#if defined(SMART_HOME_BACKEND_UDP) && (SMART_HOME_BACKEND_UDP == 1)
    __sync_wireless_state();
#endif

    /* Snapshot under lock so all fields are consistent */
    if (s_state_mutex) tal_mutex_lock(s_state_mutex);
    light_living_on  = s_state.light_living_on;
    light_bedroom_on = s_state.light_bedroom_on;
    color_bulb_on    = s_state.color_bulb_on;
    color_r          = s_state.color_r;
    color_g          = s_state.color_g;
    color_b          = s_state.color_b;
    air_conditioner_on = s_state.air_conditioner_on;
    air_conditioner_speed = s_state.air_conditioner_speed;
    doorbell_ringing = s_state.doorbell_ringing;
    if (s_state_mutex) tal_mutex_unlock(s_state_mutex);

    /* Former curtain status formatter retained out of the build for history. */
#if 0
    snprintf(buf, sizeof(buf),
             "Living room light: %s | "
             "Bedroom light: %s | "
             "Color bulb: %s (R:%d G:%d B:%d) | "
             "Curtain: %d° | "
             "Doorbell: %s",
             light_living_on  ? "ON" : "OFF",
             light_bedroom_on ? "ON" : "OFF",
             color_bulb_on    ? "ON" : "OFF",
             color_r, color_g, color_b,
             air_conditioner_on ? "ON" : "OFF",
             air_conditioner_speed,
             doorbell_ringing ? "RINGING" : "OFF");
#endif
    snprintf(buf, sizeof(buf),
             "Living room light: %s | Bedroom light: %s | "
             "Color bulb: %s (R:%d G:%d B:%d) | "
             "Air conditioner: %s (fan:%d%%) | Doorbell: %s",
             light_living_on ? "ON" : "OFF",
             light_bedroom_on ? "ON" : "OFF",
             color_bulb_on ? "ON" : "OFF",
             color_r, color_g, color_b,
             air_conditioner_on ? "ON" : "OFF", air_conditioner_speed,
             doorbell_ringing ? "RINGING" : "OFF");

    ai_mcp_return_value_set_str(ret_val, buf);
    return OPRT_OK;
}

/* ================================================================
 *  State snapshot (for tuya_main DP sync)
 * ================================================================ */

void smart_home_get_state(SMART_HOME_STATE_T *out)
{
    if (out) {
        if (s_state_mutex) tal_mutex_lock(s_state_mutex);
        *out = s_state;
        if (s_state_mutex) tal_mutex_unlock(s_state_mutex);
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

    /* Create state mutex (first call only) */
    if (!s_state_mutex) {
        rt = tal_mutex_create_init(&s_state_mutex);
        if (rt != OPRT_OK) {
            PR_ERR("[SMART_HOME] mutex init failed: %d", rt);
            return rt;
        }
    }

#if defined(SMART_HOME_BACKEND_UDP) && (SMART_HOME_BACKEND_UDP == 1)
    rt = smart_home_udp_init();
    if (rt != OPRT_OK) {
        PR_WARN("[SMART_HOME] UDP backend init deferred: %d", rt);
        rt = OPRT_OK;
    }
#endif

    /* smart_home_control */
    TUYA_CALL_ERR_RETURN(
        AI_MCP_TOOL_ADD(
            "smart_home_control",
            "Control a simulated smart home device on the breadboard.\n"
            "Devices:\n"
            "  IMPORTANT: the former curtain has been replaced by air_conditioner.\n"
            "  air_conditioner - DC motor fan on the wireless ESP32 receiver\n"
            "  light_living - Living room LED\n"
            "  light_bedroom - Bedroom LED\n"
            "  color_bulb - RGB LED\n"
            "  doorbell - Buzzer (not installed on the wireless receiver)\n"
#if 0
            "  light_living  — Living room light (yellow LED on P16)\n"
            "  light_bedroom — Bedroom light (blue LED on P14)\n"
            "  color_bulb    — RGB color bulb (3-ch PWM on P24/P25/P8)\n"
            "  curtain       — Motorized curtain (servo SG90 on P32)\n"
            "  doorbell      — Doorbell buzzer (PWM on P19)\n"
#endif
            "Actions per device:\n"
            "  air_conditioner : on, off, set_speed (value=\"0-100\")\n"
            "  light_living / light_bedroom : on, off, toggle\n"
            "  color_bulb : on, off, toggle, set_color (value=\"R,G,B\")\n"
            "  doorbell : ring, stop",
#if 0
            "  light_living / light_bedroom : on, off, toggle\n"
            "  color_bulb : on, off, toggle, set_color (value=\"R,G,B\")\n"
            "  curtain    : open, close, set_angle (value=\"0-180\")\n"
            "  doorbell   : ring, stop",
#endif
            __tool_smart_home_control, NULL,
            MCP_PROP_STR("device", "Device name: light_living, light_bedroom, "
                                   "color_bulb, air_conditioner, doorbell"),
            MCP_PROP_STR("action", "Action to perform: on, off, toggle, "
                                   "set_color, set_speed, ring, stop"),
            MCP_PROP_STR("value", "Optional parameter value "
                                  "(e.g. \"255,147,41\" for set_color, "
                                  "\"60\" for set_speed)")
        )
    );

    /* smart_home_status */
    TUYA_CALL_ERR_RETURN(
        AI_MCP_TOOL_ADD(
            "smart_home_status",
            "Query the current state of all simulated smart home devices. "
            "Returns ON/OFF status for each light, RGB values for the color bulb, "
            "fan speed for the air conditioner, and ringing status for the doorbell.",
            __tool_smart_home_status, NULL
        )
    );

    PR_DEBUG("[SMART_HOME] Tools registered: smart_home_control, smart_home_status");
    return rt;
}
