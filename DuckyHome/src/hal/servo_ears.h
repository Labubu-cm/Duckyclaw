/**
 * @file servo_ears.h
 * @brief Dual-servo "ears" — emotion-to-physical-pose mapping layer.
 *
 * Takes emotion name strings (the same ones used by the LCD GIF system:
 * "HAPPY", "SAD", "NEUTRAL", …) and translates them into coordinated
 * dual-servo movements on two 360° continuous-rotation servos.
 *
 * The mapping covers every current emotion GIF with 8 pose families,
 * each with independent left/right target angles, speeds, and optional
 * synchronized or mirrored swing animations.
 *
 * Usage:
 *   1. Call servo_ears_init() once after the display task starts.
 *   2. Call servo_ears_set_emotion("HAPPY") whenever an emotion changes.
 *
 * @version 0.1
 * @date 2026-07-06
 */

#ifndef __SERVO_EARS_H__
#define __SERVO_EARS_H__

#include "tuya_cloud_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialise both ear servos.
 *
 * Allocates and initialises two servo_360_t instances, runs calibration
 * (reverse to mechanical limit), then moves both ears to CENTER (90°).
 *
 * @return OPRT_OK on success
 */
int servo_ears_init(void);

/**
 * @brief Set the ear pose for a given emotion.
 *
 * Looks up @p emotion_name in the 27-entry emotion-to-pose table,
 * finds the corresponding pose family, and drives both servos.
 * Duplicate calls for the same pose family are silently skipped
 * (debounced).
 *
 * @param[in] emotion_name  e.g. "HAPPY", "SAD", "NEUTRAL", "ANGRY" …
 * @return OPRT_OK on success, OPRT_COM_ERROR if not initialised
 */
int servo_ears_set_emotion(const char *emotion_name);

/**
 * @brief Re-calibrate both ears (reverse to limit, then re-centre).
 *
 * Called automatically every ~20 emotion changes, but can also be
 * invoked manually (e.g. on wake from sleep).
 *
 * @return OPRT_OK on success
 */
int servo_ears_calibrate(void);

/**
 * @brief Reset both ears to centre (90°) and stop.
 *
 * @return OPRT_OK on success
 */
int servo_ears_reset(void);

#ifdef __cplusplus
}
#endif

#endif /* __SERVO_EARS_H__ */
