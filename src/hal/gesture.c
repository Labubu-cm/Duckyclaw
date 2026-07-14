/**
 * @file gesture.c
 * @brief MPU6050 gesture → emotion mapping
 *
 * Hardware wiring (ATK_T5AI_MINI_BOARD):
 *   MPU6050 SCL → P6  (I2C1 SCL, hardware)
 *   MPU6050 SDA → P7  (I2C1 SDA, hardware)
 *   MPU6050 VCC → 3.3V
 *   MPU6050 GND → GND
 *   MPU6050 AD0 → GND  (I2C addr = 0x68)
 *
 * Emotion mapping:
 *   Tap 1x → NEUTRAL      Tap 2x → SURPRISE    Tap 3x+ → ANGRY
 *   Drag L → LEFT          Drag R → RIGHT
 *   Tilt F → HAPPY         Tilt B → SAD
 *   Lift ↑ → HAPPY         Drop ↓ → SAD
 *   Shake  → SILLY (any axis)
 *   Idle 15s → SLEEP
 *
 * @copyright Copyright (c) 2021-2025 Tuya Inc. All Rights Reserved.
 */

#include "gesture.h"
#include "mpu6050.h"
#include "tkl_i2c.h"
#include "tkl_pinmux.h"
#include "tkl_system.h"
#include "tal_api.h"
#include "tal_system.h"
#include "tal_log.h"

#if defined(ENABLE_CHAT_DISPLAY2) && (ENABLE_CHAT_DISPLAY2 == 1)
#include "app_display.h"
#endif

/***********************************************************
************************macro define************************
***********************************************************/

#define GESTURE_TASK_STACK       4096
#define GESTURE_TASK_PRIO        THREAD_PRIO_2
#define GESTURE_POLL_MS          25        /* 40Hz sampling — fast enough to catch ~30ms taps */

/* I2C: P6/P7 → I2C1 hardware pair */
#define GESTURE_I2C_PORT         TUYA_I2C_NUM_1
#define GESTURE_SCL_PIN          TUYA_GPIO_NUM_6
#define GESTURE_SDA_PIN          TUYA_GPIO_NUM_7
#define GESTURE_I2C_ADDR         MPU6050_I2C_ADDR  /* AD0=GND → 0x68 */

/* Tap counter */
#define TAP_RESET_MS             2000      /* 2s no tap → reset counter */
#define IDLE_TO_SLEEP_MS         15000     /* 15s idle → SLEEP emotion */

/* Gesture cooldown (prevent spam) */
#define GESTURE_COOLDOWN_MS      800       /* 0.8s between same gesture — permits rapid interaction */

/***********************************************************
***********************typedef define***********************
***********************************************************/

/* Gesture type emitted by our state machine */
typedef enum {
    GESTURE_NONE = 0,
    GESTURE_TAP_1,
    GESTURE_TAP_2,
    GESTURE_TAP_3PLUS,
    GESTURE_DIR_LEFT,
    GESTURE_DIR_RIGHT,
    GESTURE_DIR_UP,
    GESTURE_DIR_DOWN,
    GESTURE_SHAKE_Z,
    GESTURE_SHAKE_X,
    GESTURE_SHAKE_Y,
    GESTURE_SLEEP,
} gesture_type_t;

/***********************************************************
***********************static variable**********************
***********************************************************/

static THREAD_HANDLE sg_gesture_task = NULL;

/* MPU6050 device & detector states */
static mpu6050_dev_t       g_mpu;
static mpu6050_tap_state_t g_tap;
static mpu6050_dir_state_t g_dir;
static mpu6050_shake_state_t g_shake;
static mpu6050_data_t      g_data;

/* Tap counter state machine */
static uint8_t  g_tap_count    = 0;
static uint32_t g_last_tap_tick = 0;

/* Idle / cooldown tracking: time of last gesture emission */
static uint32_t g_last_gesture_tick = 0;

/* Cooldown: don't repeat same gesture too fast */
static gesture_type_t g_last_gesture_type = GESTURE_NONE;

/* Default: not sleeping */
static bool g_is_sleeping = false;

/* B4: Consecutive I2C read failures for diagnostics */
static uint8_t g_i2c_fail_count = 0;
#define I2C_FAIL_LOG_THRESHOLD  10  /* ~500ms at 50ms poll → log warning */

/***********************************************************
****************** Emotion name strings *******************
***********************************************************/

/* Maps to ui_wechat sg_home_emotion_list strings */
#define EMO_NEUTRAL    "NEUTRAL"
#define EMO_SURPRISE   "SURPRISE"
#define EMO_ANGRY      "ANGRY"
#define EMO_LEFT       "LEFT"
#define EMO_RIGHT      "RIGHT"
#define EMO_HAPPY      "HAPPY"
#define EMO_SAD        "SAD"
#define EMO_CONFUSED   "CONFUSED"
#define EMO_SILLY      "SILLY"
#define EMO_SLEEP      "SLEEP"

/***********************************************************
***********************static functions*********************
***********************************************************/

/**
 * @brief Send emotion string to display
 */
static void __gesture_send_emotion(const char *emotion)
{
#if defined(ENABLE_CHAT_DISPLAY2) && (ENABLE_CHAT_DISPLAY2 == 1)
    if (!emotion) return;
    /* ui_set_emotion() updates BOTH home-screen and standby-screen GIF
     * objects, so the reaction is always visible regardless of which
     * screen is currently shown.  No screen-switch is needed. */
    app_display_send_msg(TY_DISPLAY_TP_EMOTION, (uint8_t *)emotion, strlen(emotion));
    PR_DEBUG("Gesture → %s", emotion);
#else
    (void)emotion;
#endif
}

/**
 * @brief Emit a gesture (with cooldown)
 * @return true if the gesture was actually emitted, false if cooldown-suppressed
 */
static bool __gesture_emit(gesture_type_t type, const char *emotion)
{
    uint32_t now = tal_system_get_millisecond();

    /* Cooldown: skip re-emission of the same gesture.  Returns false
     * so callers that need to count successful emissions (tap counter)
     * work correctly.  Direction/shake callers ignore this return value
     * and consume the frame regardless — see __process_direction /
     * __process_shake. */
    if (type == g_last_gesture_type &&
        (now - g_last_gesture_tick) < GESTURE_COOLDOWN_MS) {
        return false;
    }

    g_last_gesture_type = type;
    g_last_gesture_tick = now;
    g_is_sleeping       = (type == GESTURE_SLEEP);

    PR_NOTICE("Gesture EMIT: type=%d emotion=%s", (int)type, emotion ? emotion : "NULL");
    __gesture_send_emotion(emotion);
    return true;
}

/**
 * @brief Process tap detection with counter
 * @return true if a gesture was emitted this frame
 */
static bool __process_tap(mpu6050_data_t *data)
{
    uint32_t now = tal_system_get_millisecond();

    if (!mpu6050_tap_detect(&g_tap, data)) {
        return false;
    }

    /* Tap detected */

    /* If we were sleeping, any gesture wakes up first */
    if (g_is_sleeping) {
        g_tap_count = 1;
        g_last_tap_tick = now;
        return __gesture_emit(GESTURE_TAP_1, EMO_NEUTRAL);
    }

    /* Check if tap window expired → reset counter */
    if ((now - g_last_tap_tick) > TAP_RESET_MS) {
        g_tap_count = 0;
    }

    g_tap_count++;
    g_last_tap_tick = now;

    switch (g_tap_count) {
    case 1:
        return __gesture_emit(GESTURE_TAP_1, EMO_NEUTRAL);
    case 2:
        (void)__gesture_emit(GESTURE_TAP_2, EMO_SURPRISE);
        return true;  /* frame consumed; counter advances to 3+ */
    default: /* 3+ */
        (void)__gesture_emit(GESTURE_TAP_3PLUS, EMO_ANGRY);
        g_tap_count = 0;  /* reset after final gesture */
        return true;
    }
}

/**
 * @brief Process direction detection
 * @return true if a gesture was emitted this frame
 */
static bool __process_direction(mpu6050_data_t *data)
{
    mpu6050_direction_t dir = mpu6050_get_direction(&g_dir, data);

    switch (dir) {
    case MPU6050_DIR_RIGHT:
        (void)__gesture_emit(GESTURE_DIR_RIGHT, EMO_RIGHT);
        return true;  /* frame consumed — don't leak to shake */
    case MPU6050_DIR_LEFT:
        (void)__gesture_emit(GESTURE_DIR_LEFT, EMO_LEFT);
        return true;
    case MPU6050_DIR_UP:
        (void)__gesture_emit(GESTURE_DIR_UP, EMO_HAPPY);
        return true;
    case MPU6050_DIR_DOWN:
        (void)__gesture_emit(GESTURE_DIR_DOWN, EMO_SAD);
        return true;
    case MPU6050_DIR_UP_Z:
        (void)__gesture_emit(GESTURE_DIR_UP, EMO_HAPPY);
        return true;
    case MPU6050_DIR_DOWN_Z:
        (void)__gesture_emit(GESTURE_DIR_DOWN, EMO_SAD);
        return true;
    default:
        return false;
    }
}

/**
 * @brief Process shake detection
 * @return true if a gesture was emitted this frame
 */
static bool __process_shake(mpu6050_data_t *data)
{
    mpu6050_shake_result_t result;

    if (!mpu6050_shake_detect(&g_shake, data, &result)) {
        return false;
    }

    /* Unified shake: any axis → SILLY */
    if (result.axis == MPU6050_SHAKE_X || result.axis == MPU6050_SHAKE_Y
                                       || result.axis == MPU6050_SHAKE_Z) {
        (void)__gesture_emit(GESTURE_SHAKE_X, EMO_SILLY);
        return true;  /* frame consumed — don't leak to idle */
    }
    return false;
}

/**
 * @brief Check idle timeout → sleep
 */
static void __process_idle(void)
{
    uint32_t now = tal_system_get_millisecond();

    if (now - g_last_gesture_tick < IDLE_TO_SLEEP_MS) {
        return;
    }

    if (g_is_sleeping) {
        return;  /* already sleeping */
    }

    /* Reset all state on entering sleep */
    g_tap_count      = 0;
    g_last_tap_tick  = 0;
    g_is_sleeping    = true;

    (void)__gesture_emit(GESTURE_SLEEP, EMO_SLEEP);
}

/**
 * @brief Gesture detection task
 */
static void __gesture_task(void *arg)
{
    OPERATE_RET ret;
    TUYA_IIC_BASE_CFG_T i2c_cfg = {
        .role       = TUYA_IIC_MODE_MASTER,
        .speed      = TUYA_IIC_BUS_SPEED_100K,
        .addr_width = TUYA_IIC_ADDRESS_7BIT,
    };

    (void)arg;

    PR_NOTICE("Gesture: init I2C1 (P6=SCL, P7=SDA)");

    /* Configure I2C pinmux — P6/P7 is a hardware I2C1 pair on T5AI */
    tkl_io_pinmux_config(GESTURE_SCL_PIN, TUYA_IIC1_SCL);
    tkl_io_pinmux_config(GESTURE_SDA_PIN, TUYA_IIC1_SDA);

    ret = tkl_i2c_init(GESTURE_I2C_PORT, &i2c_cfg);
    if (ret != OPRT_OK) {
        PR_ERR("Gesture: I2C init fail: %d", ret);
        return;
    }

    /* Configure MPU6050 */
    g_mpu.i2c_port        = GESTURE_I2C_PORT;
    g_mpu.i2c_addr        = GESTURE_I2C_ADDR;
    g_mpu.accel_range     = MPU6050_ACCEL_4G;
    g_mpu.gyro_range      = MPU6050_GYRO_500DPS;
    g_mpu.dlpf_cfg        = MPU6050_DLPF_BW_44HZ;
    g_mpu.sample_rate_div = 9;  /* 1000/(1+9) = 100Hz */

    ret = mpu6050_init(&g_mpu);
    if (ret != OPRT_OK) {
        PR_ERR("Gesture: MPU6050 init fail (%d). Check wiring!", ret);
        return;
    }

    /* Initialize gesture detectors */
    mpu6050_tap_init(&g_tap, 2.5f, 200);    /* threshold=2.5 m/s^2, 200ms cooldown */
    mpu6050_dir_init(&g_dir, 1.5f);          /* threshold=1.5 m/s^2 (sensitive for drag/lift on table) */
    mpu6050_shake_init(&g_shake, 800, GESTURE_POLL_MS, 3, 2.5f, 1500);
    /* 800ms window, 25ms samples, 3 crossings, 2.5 amp, 1.5s cooldown */

    g_last_gesture_tick = tal_system_get_millisecond();
    g_is_sleeping       = false;

    PR_NOTICE("Gesture: ready");

    uint32_t debug_tick = 0;
    while (1) {
        bool frame_consumed = false;

        tal_system_sleep(GESTURE_POLL_MS);

        ret = mpu6050_read_data(&g_mpu, &g_data);
        if (ret != OPRT_OK) {
            /* B4: Track consecutive I2C failures for diagnostics */
            g_i2c_fail_count++;
            if (g_i2c_fail_count == I2C_FAIL_LOG_THRESHOLD) {
                PR_ERR("Gesture: I2C read failing (%u consecutive errors "
                       "at %ums poll — check MPU6050 wiring!)",
                       g_i2c_fail_count, GESTURE_POLL_MS);
            }
            continue;
        }
        /* Success: reset fail counter */
        if (g_i2c_fail_count >= I2C_FAIL_LOG_THRESHOLD) {
            PR_NOTICE("Gesture: I2C recovered after %u failures",
                      g_i2c_fail_count);
        }
        g_i2c_fail_count = 0;

        /* Periodic raw data dump for diagnostics (every ~2s) */
        {
            uint32_t now = tal_system_get_millisecond();
            if (now - debug_tick > 2000) {
                debug_tick = now;
                PR_DEBUG("Gesture raw: acc=(%.2f,%.2f,%.2f) gyro=(%.1f,%.1f,%.1f) temp=%.1fC",
                         g_data.acc_x, g_data.acc_y, g_data.acc_z,
                         g_data.gyro_x, g_data.gyro_y, g_data.gyro_z,
                         g_data.temp);
            }
        }

        /* B5: One gesture per frame.
         * Priority: tap > direction > shake > idle.
         * Once a gesture is emitted, the remaining detectors are skipped
         * so a single physical motion doesn't trigger multiple emotions. */
        frame_consumed  = __process_tap(&g_data);
        if (!frame_consumed) frame_consumed = __process_direction(&g_data);
        if (!frame_consumed) frame_consumed = __process_shake(&g_data);
        if (!frame_consumed) __process_idle();
    }
}

/***********************************************************
***********************public API***************************
***********************************************************/

OPERATE_RET gesture_init(void)
{
    OPERATE_RET ret;
    THREAD_CFG_T cfg = {
        .thrdname   = "gesture",
        .priority   = GESTURE_TASK_PRIO,
        .stackDepth = GESTURE_TASK_STACK,
    };

    ret = tal_thread_create_and_start(&sg_gesture_task, NULL, NULL,
                                      __gesture_task, NULL, &cfg);
    if (ret != OPRT_OK) {
        PR_ERR("Gesture: task create fail: %d", ret);
        return ret;
    }

    PR_NOTICE("Gesture: task started");
    return OPRT_OK;
}
