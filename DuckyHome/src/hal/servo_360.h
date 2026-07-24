/**
 * @file servo_360.h
 * @brief 360° continuous-rotation servo driver via PWM
 *
 * Controls SG90-style 360° modified servos using 50 Hz PWM.
 * These servos use pulse width to control speed/direction, not angle:
 *   - 1.5 ms (duty 750) = stop
 *   - >1.5 ms           = clockwise (forward)
 *   - <1.5 ms           = counter-clockwise (reverse)
 *
 * Since there is no position feedback, this driver tracks angle via
 * timing estimation and supports mechanical-limit calibration.
 *
 * @version 0.1
 * @date 2026-07-06
 */

#ifndef __SERVO_360_H__
#define __SERVO_360_H__

#include "tuya_cloud_types.h"
#include "tkl_pwm.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ================================================================
 *  PWM timing constants (50 Hz, cycle = 10000 ticks)
 * ================================================================ */

/** Duty corresponding to 1.5 ms stop pulse */
#define SERVO_360_DUTY_STOP       750

/** Minimum duty (0.5 ms, full reverse) */
#define SERVO_360_DUTY_MIN        250

/** Maximum duty (2.5 ms, full forward) */
#define SERVO_360_DUTY_MAX       1250

/** Dead-zone width in duty ticks (~10 us): values within ±8 of
 *  STOP are treated as stop to avoid jitter. */
#define SERVO_360_DEADZONE          8

/* ================================================================
 *  Speed presets — calibrate on actual hardware
 * ================================================================ */

/** Duty offset from STOP for slow movements */
#define SERVO_360_DUTY_SLOW        80

/** Duty offset from STOP for fast movements */
#define SERVO_360_DUTY_FAST       200

/** Estimated angular speed at SLOW offset (degrees / second) */
#define SERVO_360_SPEED_SLOW_DPS  120

/** Estimated angular speed at FAST offset (degrees / second) */
#define SERVO_360_SPEED_FAST_DPS  300

/* ================================================================
 *  Calibration
 * ================================================================ */

/** Maximum time to spin in reverse during calibration (ms) */
#define SERVO_360_MAX_CALIBRATE_MS  1500

/** Cooldown after hitting the mechanical limit (ms) */
#define SERVO_360_CALIBRATE_COOLDOWN_MS  100

/* ================================================================
 *  Angle range
 * ================================================================ */

#define SERVO_360_ANGLE_MIN           0
#define SERVO_360_ANGLE_MAX         180
#define SERVO_360_ANGLE_CENTER       90

/* ================================================================
 *  Data structures
 * ================================================================ */

/**
 * @brief 360° servo device instance.
 *
 * All fields except @p pwm_channel are initialised by servo_360_init()
 * and updated by the driver.
 */
typedef struct {
    TUYA_PWM_NUM_E  pwm_channel;      /**< PWM channel number (0–5)       */
    uint16_t        duty_stop;        /**< Duty for stop (default 750)    */
    uint16_t        duty_slow;        /**< Duty offset for slow speed     */
    uint16_t        duty_fast;        /**< Duty offset for fast speed     */
    uint16_t        deadzone;         /**< Dead-zone width in duty ticks  */
    uint16_t        speed_slow_dps;   /**< Slow angular speed (deg/s)     */
    uint16_t        speed_fast_dps;   /**< Fast angular speed (deg/s)     */
    int16_t         current_angle;    /**< Estimated angle (0–180)        */
    uint8_t         is_calibrated;    /**< 1 = calibration completed      */
    uint32_t        last_move_ms;     /**< Timestamp of last movement end */
} servo_360_t;

/* ================================================================
 *  API
 * ================================================================ */

/**
 * @brief Initialise a 360° servo.
 *
 * Stores configuration but does NOT start the PWM output.
 * Call servo_360_calibrate() afterwards to establish the zero position.
 *
 * @param[in,out] dev    Device struct (caller-allocated)
 * @param[in]     pwm_ch PWM channel number (TUYA_PWM_NUM_0 .. TUYA_PWM_NUM_5)
 * @return OPRT_OK on success
 */
int servo_360_init(servo_360_t *dev, TUYA_PWM_NUM_E pwm_ch);

/**
 * @brief Calibrate by reversing to the mechanical limit.
 *
 * Spins the servo in reverse at slow speed until the limit is hit
 * (timed out), then sets current_angle = 0 and is_calibrated = 1.
 *
 * @param[in,out] dev Initialised device
 * @return OPRT_OK on success
 */
int servo_360_calibrate(servo_360_t *dev);

/**
 * @brief Set raw speed via PWM duty offset.
 *
 * Positive → forward (clockwise), negative → reverse.
 * Values within the dead-zone are snapped to STOP.
 *
 * @param[in,out] dev        Device
 * @param[in]     speed_duty Signed duty offset from STOP
 * @return OPRT_OK on success
 */
int servo_360_set_speed(servo_360_t *dev, int16_t speed_duty);

/**
 * @brief Move to a target angle using timed open-loop control.
 *
 * Computes the delta from current_angle, picks an appropriate speed,
 * spins the servo for the required duration, then stops.
 * Updates current_angle on completion.
 *
 * @note  This is a BLOCKING call — it uses tal_system_sleep() internally.
 *        Typical durations: 0.3–1.5 s depending on delta and speed.
 *
 * @param[in,out] dev          Device (must be calibrated)
 * @param[in]     target_angle Desired angle (0–180)
 * @param[in]     speed_dps    Angular speed in deg/s (use SPEED_SLOW_DPS
 *                             or SPEED_FAST_DPS constants, or a custom value)
 * @return OPRT_OK on success, OPRT_COM_ERROR if not calibrated
 */
int servo_360_move_to(servo_360_t *dev, uint16_t target_angle, uint16_t speed_dps);

/**
 * @brief Start moving toward target angle (non-blocking).
 *
 * Sets the PWM speed/direction and returns immediately.
 * Call servo_360_move_wait() with the returned duration, then
 * servo_360_stop() (or call servo_360_move_finish() to do both).
 *
 * @param[in,out] dev          Device (must be calibrated)
 * @param[in]     target_angle Desired angle (0–180)
 * @param[in]     speed_dps    Angular speed in deg/s
 * @param[out]    duration_ms  How long to wait before stopping (ms)
 * @return OPRT_OK on success
 */
int servo_360_move_start(servo_360_t *dev, uint16_t target_angle,
                          uint16_t speed_dps, uint32_t *duration_ms);

/**
 * @brief Wait for movement duration and stop the servo.
 *
 * Convenience wrapper: sleep then stop.  Call this after
 * servo_360_move_start() once per servo, or use the paired
 * servo_360_move_dual_start() below for true parallel moves.
 *
 * @param[in,out] dev         Device
 * @param[in]     duration_ms Sleep duration (from move_start)
 * @return OPRT_OK on success
 */
int servo_360_move_finish(servo_360_t *dev, uint16_t target_angle,
                           uint32_t duration_ms);

/**
 * @brief Stop the servo immediately (send STOP pulse).
 *
 * @param[in,out] dev Device
 * @return OPRT_OK on success
 */
int servo_360_stop(servo_360_t *dev);

/**
 * @brief De-initialise the servo (stop PWM and release the channel).
 *
 * @param[in,out] dev Device
 * @return OPRT_OK on success
 */
int servo_360_deinit(servo_360_t *dev);

#ifdef __cplusplus
}
#endif

#endif /* __SERVO_360_H__ */
