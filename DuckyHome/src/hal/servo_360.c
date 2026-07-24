/**
 * @file servo_360.c
 * @brief 360° continuous-rotation servo driver implementation.
 *
 * Uses the TuyaOpen TKL PWM API (tkl_pwm_*) at 50 Hz to control
 * SG90-style 360° modified servos.  Speed is proportional to the
 * offset of the PWM pulse width from the 1.5 ms stop position.
 *
 * No positional feedback — angle is estimated purely from move timing.
 * Calibration against a mechanical end-stop resets the estimate.
 *
 * Reference: tool_smart_home.c for TKL PWM init / duty-update patterns.
 *
 * @version 0.1
 * @date 2026-07-06
 */

#include "servo_360.h"
#include "tal_api.h"
#include "tal_system.h"
#include <string.h>

/* Absolute value helper (avoid dragging in math.h for one function) */
#define ABS(x) ((x) < 0 ? -(x) : (x))

/* ================================================================
 *  Internal helpers
 * ================================================================ */

/**
 * @brief Initialise (or re-init) the PWM channel with 50 Hz output.
 *
 * On T5 the PWM driver may reject tkl_pwm_init() on an already-active
 * channel, so we shortcut to duty-set when the channel is running.
 * We track initialisation with a static lookup table (same pattern
 * used in tool_smart_home.c).
 */
static bool s_pwm_initialized[TUYA_PWM_NUM_MAX] = {false};

static int __pwm_init_50hz(TUYA_PWM_NUM_E ch, uint32_t duty)
{
    OPERATE_RET rt = OPRT_OK;

    if (!s_pwm_initialized[ch]) {
        TUYA_PWM_BASE_CFG_T cfg = {
            .duty       = duty,
            .cycle      = 10000,          /* 0–10000 = 0–100 %            */
            .frequency  = 50,             /* 50 Hz → 20 ms period         */
            .polarity   = TUYA_PWM_POSITIVE,
            .count_mode = TUYA_PWM_CNT_UP,
        };

        rt = tkl_pwm_init(ch, &cfg);
        if (rt != OPRT_OK) {
            return rt;
        }
        s_pwm_initialized[ch] = true;
    } else {
        rt = tkl_pwm_duty_set(ch, duty);
        if (rt != OPRT_OK) {
            return rt;
        }
    }

    rt = tkl_pwm_start(ch);
    return rt;
}

/**
 * @brief Convert a signed speed offset to an absolute duty value,
 *        clamping to valid range and respecting the dead-zone.
 *
 * @param dev       Device
 * @param speed_duty Signed offset from STOP (negative = reverse)
 * @return Absolute duty value suitable for tkl_pwm_duty_set()
 */
static uint32_t __speed_to_duty(const servo_360_t *dev, int16_t speed_duty)
{
    uint32_t duty;

    /* Dead-zone: snap to STOP if within ±deadzone */
    if (speed_duty >= -(int16_t)(dev->deadzone) &&
        speed_duty <=  (int16_t)(dev->deadzone)) {
        return dev->duty_stop;
    }

    duty = (uint32_t)((int32_t)dev->duty_stop + (int32_t)speed_duty);

    if (duty < SERVO_360_DUTY_MIN) duty = SERVO_360_DUTY_MIN;
    if (duty > SERVO_360_DUTY_MAX) duty = SERVO_360_DUTY_MAX;

    return duty;
}

static __attribute__((unused)) int16_t __duty_to_speed(const servo_360_t *dev, uint32_t duty)
{
    if (duty >= dev->duty_stop + dev->deadzone) {
        return (int16_t)(duty - dev->duty_stop);
    } else if (duty + dev->deadzone <= dev->duty_stop) {
        return -(int16_t)(dev->duty_stop - duty);
    }
    return 0;
}

/* ================================================================
 *  Public API
 * ================================================================ */

int servo_360_init(servo_360_t *dev, TUYA_PWM_NUM_E pwm_ch)
{
    if (!dev) return OPRT_INVALID_PARM;

    memset(dev, 0, sizeof(*dev));

    dev->pwm_channel   = pwm_ch;
    dev->duty_stop     = SERVO_360_DUTY_STOP;
    dev->duty_slow     = SERVO_360_DUTY_SLOW;
    dev->duty_fast     = SERVO_360_DUTY_FAST;
    dev->deadzone      = SERVO_360_DEADZONE;
    dev->speed_slow_dps = SERVO_360_SPEED_SLOW_DPS;
    dev->speed_fast_dps = SERVO_360_SPEED_FAST_DPS;
    dev->current_angle = SERVO_360_ANGLE_CENTER; /* assume centred    */
    dev->is_calibrated = 0;
    dev->last_move_ms  = 0;

    /* Initialise PWM with STOP pulse so the servo is idle */
    int rt = __pwm_init_50hz(dev->pwm_channel, dev->duty_stop);
    if (rt != OPRT_OK) {
        return rt;
    }

    return OPRT_OK;
}

int servo_360_calibrate(servo_360_t *dev)
{
    if (!dev) return OPRT_INVALID_PARM;

    /* Step 1: spin in reverse (slow speed) until mechanical limit.
     *         Since we cannot detect the limit electronically, we time it.
     *         MAX_CALIBRATE_MS should be enough to cover the full 180°
     *         range at slow speed (~1.5 s for 180° at 120°/s).
     *         After that the servo stalls harmlessly at the mechanical stop. */
    int rt = servo_360_set_speed(dev, -(int16_t)(dev->duty_slow));
    if (rt != OPRT_OK) return rt;

    tal_system_sleep(SERVO_360_MAX_CALIBRATE_MS);

    /* Step 2: stop and let the servo settle */
    rt = servo_360_stop(dev);
    if (rt != OPRT_OK) return rt;

    tal_system_sleep(SERVO_360_CALIBRATE_COOLDOWN_MS);

    /* Step 3: set angle to minimum (mechanical zero) */
    dev->current_angle = SERVO_360_ANGLE_MIN;
    dev->is_calibrated = 1;
    dev->last_move_ms  = tal_system_get_millisecond();

    return OPRT_OK;
}

int servo_360_set_speed(servo_360_t *dev, int16_t speed_duty)
{
    if (!dev) return OPRT_INVALID_PARM;

    uint32_t duty = __speed_to_duty(dev, speed_duty);
    return tkl_pwm_duty_set(dev->pwm_channel, duty);
}

/* ================================================================
 *  Shared: compute speed offset and duration for a move
 * ================================================================ */

static int __calc_move(const servo_360_t *dev, uint16_t target_angle,
                        uint16_t speed_dps,
                        int16_t *speed_offset, uint32_t *duration_ms)
{
    int16_t delta = (int16_t)target_angle - dev->current_angle;
    if (delta == 0) {
        *speed_offset = 0;
        *duration_ms  = 0;
        return 0;                                   /* already there  */
    }

    if (speed_dps == 0) speed_dps = dev->speed_slow_dps;

    if (ABS(delta) > 45) {
        *speed_offset = (int16_t)dev->duty_fast;
    } else {
        *speed_offset = (int16_t)dev->duty_slow;
    }
    if (delta < 0) *speed_offset = -*speed_offset;

    *duration_ms = (uint32_t)((uint32_t)ABS(delta) * 1000 / speed_dps);
    if (*duration_ms < 50) *duration_ms = 50;

    return 1;                                       /* needs movement  */
}

int servo_360_move_to(servo_360_t *dev, uint16_t target_angle, uint16_t speed_dps)
{
    if (!dev) return OPRT_INVALID_PARM;
    if (!dev->is_calibrated) return OPRT_COM_ERROR;
    if (target_angle > SERVO_360_ANGLE_MAX) target_angle = SERVO_360_ANGLE_MAX;

    int16_t   speed_offset;
    uint32_t  duration_ms;
    if (!__calc_move(dev, target_angle, speed_dps, &speed_offset, &duration_ms))
        return OPRT_OK;

    int rt = servo_360_set_speed(dev, speed_offset);
    if (rt != OPRT_OK) return rt;

    tal_system_sleep(duration_ms);

    rt = servo_360_stop(dev);
    if (rt != OPRT_OK) return rt;

    dev->current_angle = (int16_t)target_angle;
    dev->last_move_ms  = tal_system_get_millisecond();
    return OPRT_OK;
}

int servo_360_move_start(servo_360_t *dev, uint16_t target_angle,
                          uint16_t speed_dps, uint32_t *duration_ms)
{
    if (!dev || !duration_ms) return OPRT_INVALID_PARM;
    if (!dev->is_calibrated)  return OPRT_COM_ERROR;
    if (target_angle > SERVO_360_ANGLE_MAX) target_angle = SERVO_360_ANGLE_MAX;

    int16_t speed_offset;
    if (!__calc_move(dev, target_angle, speed_dps, &speed_offset, duration_ms)) {
        *duration_ms = 0;
        return OPRT_OK;
    }

    int rt = servo_360_set_speed(dev, speed_offset);
    if (rt == OPRT_OK) dev->current_angle = (int16_t)target_angle;
    return rt;
}

int servo_360_move_finish(servo_360_t *dev, uint16_t target_angle,
                           uint32_t duration_ms)
{
    (void)target_angle;
    (void)duration_ms;
    if (!dev) return OPRT_INVALID_PARM;

    int rt = servo_360_stop(dev);
    if (rt == OPRT_OK) {
        dev->last_move_ms = tal_system_get_millisecond();
    }
    return rt;
}

int servo_360_stop(servo_360_t *dev)
{
    if (!dev) return OPRT_INVALID_PARM;

    return tkl_pwm_duty_set(dev->pwm_channel, dev->duty_stop);
}

int servo_360_deinit(servo_360_t *dev)
{
    if (!dev) return OPRT_INVALID_PARM;

    tkl_pwm_stop(dev->pwm_channel);
    tkl_pwm_deinit(dev->pwm_channel);
    s_pwm_initialized[dev->pwm_channel] = false;

    dev->is_calibrated = 0;
    return OPRT_OK;
}
