/**
 * @file mpu6050.h
 * @brief MPU6050 6-axis IMU driver (I2C) for TuyaOpen
 *
 * Ported from common STM32 MPU6050 drivers, adapted to TuyaOpen tkl_i2c HAL.
 *
 * @copyright Copyright (c) 2021-2025 Tuya Inc. All Rights Reserved.
 */

#ifndef __MPU6050_H__
#define __MPU6050_H__

#include <stdint.h>
#include <stdbool.h>
#include "tuya_cloud_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/***********************************************************
************************macro define************************
***********************************************************/

/* MPU6050 I2C address (AD0 = GND) */
#define MPU6050_I2C_ADDR            0x68
/* MPU6050 I2C address (AD0 = VCC) */
#define MPU6050_I2C_ADDR_ALT        0x69

/* MPU6050 Register Map */
#define MPU6050_REG_SELF_TEST_X     0x0D
#define MPU6050_REG_SELF_TEST_Y     0x0E
#define MPU6050_REG_SELF_TEST_Z     0x0F
#define MPU6050_REG_SELF_TEST_A     0x10
#define MPU6050_REG_SMPLRT_DIV      0x19
#define MPU6050_REG_CONFIG          0x1A
#define MPU6050_REG_GYRO_CONFIG     0x1B
#define MPU6050_REG_ACCEL_CONFIG    0x1C
#define MPU6050_REG_FIFO_EN         0x23
#define MPU6050_REG_I2C_MST_CTRL   0x24
#define MPU6050_REG_INT_PIN_CFG     0x37
#define MPU6050_REG_INT_ENABLE      0x38
#define MPU6050_REG_INT_STATUS      0x3A
#define MPU6050_REG_ACCEL_XOUT_H    0x3B
#define MPU6050_REG_ACCEL_XOUT_L    0x3C
#define MPU6050_REG_ACCEL_YOUT_H    0x3D
#define MPU6050_REG_ACCEL_YOUT_L    0x3E
#define MPU6050_REG_ACCEL_ZOUT_H    0x3F
#define MPU6050_REG_ACCEL_ZOUT_L    0x40
#define MPU6050_REG_TEMP_OUT_H      0x41
#define MPU6050_REG_TEMP_OUT_L      0x42
#define MPU6050_REG_GYRO_XOUT_H     0x43
#define MPU6050_REG_GYRO_XOUT_L     0x44
#define MPU6050_REG_GYRO_YOUT_H     0x45
#define MPU6050_REG_GYRO_YOUT_L     0x46
#define MPU6050_REG_GYRO_ZOUT_H     0x47
#define MPU6050_REG_GYRO_ZOUT_L     0x48
#define MPU6050_REG_SIGNAL_PATH_RST 0x68
#define MPU6050_REG_USER_CTRL       0x6A
#define MPU6050_REG_PWR_MGMT_1      0x6B
#define MPU6050_REG_PWR_MGMT_2      0x6C
#define MPU6050_REG_WHO_AM_I        0x75

/* Accelerometer range */
#define MPU6050_ACCEL_RANGE_2G      0x00  /* +/- 2g  (16384 LSB/g) */
#define MPU6050_ACCEL_RANGE_4G      0x08  /* +/- 4g  (8192 LSB/g)  */
#define MPU6050_ACCEL_RANGE_8G      0x10  /* +/- 8g  (4096 LSB/g)  */
#define MPU6050_ACCEL_RANGE_16G     0x18  /* +/- 16g (2048 LSB/g)  */

/* Gyroscope range */
#define MPU6050_GYRO_RANGE_250DPS   0x00  /* +/- 250 deg/s  (131 LSB/deg/s)  */
#define MPU6050_GYRO_RANGE_500DPS   0x08  /* +/- 500 deg/s  (65.5 LSB/deg/s) */
#define MPU6050_GYRO_RANGE_1000DPS  0x10  /* +/- 1000 deg/s (32.8 LSB/deg/s) */
#define MPU6050_GYRO_RANGE_2000DPS  0x18  /* +/- 2000 deg/s (16.4 LSB/deg/s) */

/* DLPF (Digital Low Pass Filter) bandwidth */
#define MPU6050_DLPF_BW_260HZ       0x00
#define MPU6050_DLPF_BW_184HZ       0x01
#define MPU6050_DLPF_BW_94HZ        0x02
#define MPU6050_DLPF_BW_44HZ        0x03
#define MPU6050_DLPF_BW_21HZ        0x04
#define MPU6050_DLPF_BW_10HZ        0x05
#define MPU6050_DLPF_BW_5HZ         0x06

/* Clock source */
#define MPU6050_CLK_INTERNAL_8MHZ   0x00
#define MPU6050_CLK_PLL_X_GYRO      0x01
#define MPU6050_CLK_PLL_Y_GYRO      0x02
#define MPU6050_CLK_PLL_Z_GYRO      0x03
#define MPU6050_CLK_PLL_EXT_32K     0x04
#define MPU6050_CLK_PLL_EXT_19M     0x05
#define MPU6050_CLK_STOP             0x07

/***********************************************************
***********************typedef define***********************
***********************************************************/

/**
 * @brief MPU6050 accelerometer range
 */
typedef enum {
    MPU6050_ACCEL_2G  = MPU6050_ACCEL_RANGE_2G,
    MPU6050_ACCEL_4G  = MPU6050_ACCEL_RANGE_4G,
    MPU6050_ACCEL_8G  = MPU6050_ACCEL_RANGE_8G,
    MPU6050_ACCEL_16G = MPU6050_ACCEL_RANGE_16G,
} mpu6050_accel_range_t;

/**
 * @brief MPU6050 gyroscope range
 */
typedef enum {
    MPU6050_GYRO_250DPS  = MPU6050_GYRO_RANGE_250DPS,
    MPU6050_GYRO_500DPS  = MPU6050_GYRO_RANGE_500DPS,
    MPU6050_GYRO_1000DPS = MPU6050_GYRO_RANGE_1000DPS,
    MPU6050_GYRO_2000DPS = MPU6050_GYRO_RANGE_2000DPS,
} mpu6050_gyro_range_t;

/**
 * @brief MPU6050 sensor data
 */
typedef struct {
    float acc_x;    /* Acceleration X (m/s^2) */
    float acc_y;    /* Acceleration Y (m/s^2) */
    float acc_z;    /* Acceleration Z (m/s^2) */
    float gyro_x;   /* Angular velocity X (deg/s) */
    float gyro_y;   /* Angular velocity Y (deg/s) */
    float gyro_z;   /* Angular velocity Z (deg/s) */
    float temp;     /* Temperature (Celsius) */
} mpu6050_data_t;

/**
 * @brief MPU6050 raw data (16-bit signed)
 */
typedef struct {
    int16_t acc_x;
    int16_t acc_y;
    int16_t acc_z;
    int16_t gyro_x;
    int16_t gyro_y;
    int16_t gyro_z;
    int16_t temp;
} mpu6050_raw_data_t;

/**
 * @brief MPU6050 configuration
 */
typedef struct {
    TUYA_I2C_NUM_E     i2c_port;
    uint8_t             i2c_addr;
    mpu6050_accel_range_t accel_range;
    mpu6050_gyro_range_t  gyro_range;
    uint8_t             dlpf_cfg;
    uint8_t             sample_rate_div;
    bool                initialized;
} mpu6050_dev_t;

/**
 * @brief Tap detection state
 */
typedef struct {
    float prev_acc_x;       /* Previous accel X */
    float prev_acc_y;       /* Previous accel Y */
    float prev_acc_z;       /* Previous accel Z */
    float threshold;        /* Tap detection threshold (m/s^2) */
    uint32_t cooldown_ms;   /* Minimum interval between taps (ms) */
    uint32_t last_tap_tick; /* Tick of last detected tap */
    bool prev_valid;        /* Whether prev data is valid */
} mpu6050_tap_state_t;

/**
 * @brief Movement direction
 */
typedef enum {
    MPU6050_DIR_NONE   = 0,  /* No significant movement */
    MPU6050_DIR_RIGHT  = 1,  /* +X (horizontal right) */
    MPU6050_DIR_LEFT   = 2,  /* -X (horizontal left) */
    MPU6050_DIR_UP     = 3,  /* +Y (forward) */
    MPU6050_DIR_DOWN   = 4,  /* -Y (backward) */
    MPU6050_DIR_UP_Z   = 5,  /* +Z (lift / upward) */
    MPU6050_DIR_DOWN_Z = 6,  /* -Z (drop / downward) */
} mpu6050_direction_t;

/**
 * @brief Direction detection state
 */
typedef struct {
    float baseline_acc_x;   /* Baseline accel X (gravity component) */
    float baseline_acc_y;   /* Baseline accel Y */
    float baseline_acc_z;   /* Baseline accel Z */
    float threshold;        /* Min accel delta to report direction (m/s^2) */
    float alpha;            /* EMA decay coefficient for baseline drift
                               correction.  0.003 → ~23 s half-life at 20 Hz.
                               0.0 disables drift tracking. */
    bool  baseline_valid;   /* Whether baseline has been captured */
} mpu6050_dir_state_t;

/**
 * @brief Shake axis
 */
typedef enum {
    MPU6050_SHAKE_NONE = 0, /* No shake */
    MPU6050_SHAKE_X    = 1, /* Shake along X axis */
    MPU6050_SHAKE_Y    = 2, /* Shake along Y axis */
    MPU6050_SHAKE_Z    = 3, /* Shake along Z axis */
} mpu6050_shake_axis_t;

/**
 * @brief Shake detection result
 */
typedef struct {
    mpu6050_shake_axis_t axis;      /* Which axis was shaken */
    float                intensity; /* Shake intensity (max peak-to-peak m/s^2) */
} mpu6050_shake_result_t;

/* Shake detection ring buffer size (number of samples) */
#define MPU6050_SHAKE_BUF_SIZE  32

/**
 * @brief Shake detection state
 */
typedef struct {
    float buf_x[MPU6050_SHAKE_BUF_SIZE];  /* Accel history X */
    float buf_y[MPU6050_SHAKE_BUF_SIZE];  /* Accel history Y */
    float buf_z[MPU6050_SHAKE_BUF_SIZE];  /* Accel history Z */
    uint8_t  buf_idx;                       /* Current write index */
    uint8_t  buf_count;                     /* Number of valid samples */
    uint32_t window_ms;                     /* Detection window (ms) */
    uint32_t sample_interval_ms;            /* Expected interval between samples (ms) */
    uint32_t last_sample_tick;              /* Tick of last sample */
    uint8_t  min_crossings;                 /* Min zero-crossings to report shake */
    float    min_amplitude;                 /* Min peak-to-peak amplitude (m/s^2) */
    uint32_t cooldown_ms;                   /* Cooldown between shakes */
    uint32_t last_shake_tick;               /* Tick of last shake */
} mpu6050_shake_state_t;

/***********************************************************
***********************function define**********************
***********************************************************/

/**
 * @brief Initialize MPU6050 sensor
 * @param dev Pointer to MPU6050 device structure
 *        (i2c_port and i2c_addr must be set before calling)
 * @return OPRT_OK on success
 */
OPERATE_RET mpu6050_init(mpu6050_dev_t *dev);

/**
 * @brief Deinitialize MPU6050
 * @param dev Pointer to MPU6050 device structure
 * @return OPRT_OK on success
 */
OPERATE_RET mpu6050_deinit(mpu6050_dev_t *dev);

/**
 * @brief Read WHO_AM_I register (should return 0x68)
 * @param dev Pointer to MPU6050 device structure
 * @param who Pointer to store WHO_AM_I value
 * @return OPRT_OK on success
 */
OPERATE_RET mpu6050_read_who_am_i(mpu6050_dev_t *dev, uint8_t *who);

/**
 * @brief Read all sensor data (accel + gyro + temp)
 * @param dev Pointer to MPU6050 device structure
 * @param data Pointer to store converted data (m/s^2, deg/s, Celsius)
 * @return OPRT_OK on success
 */
OPERATE_RET mpu6050_read_data(mpu6050_dev_t *dev, mpu6050_data_t *data);

/**
 * @brief Read raw sensor data (16-bit signed)
 * @param dev Pointer to MPU6050 device structure
 * @param raw Pointer to store raw data
 * @return OPRT_OK on success
 */
OPERATE_RET mpu6050_read_raw(mpu6050_dev_t *dev, mpu6050_raw_data_t *raw);

/**
 * @brief Read accelerometer only (m/s^2)
 * @param dev Pointer to MPU6050 device structure
 * @param acc_x Pointer to store X acceleration
 * @param acc_y Pointer to store Y acceleration
 * @param acc_z Pointer to store Z acceleration
 * @return OPRT_OK on success
 */
OPERATE_RET mpu6050_read_accel(mpu6050_dev_t *dev, float *acc_x, float *acc_y, float *acc_z);

/**
 * @brief Read gyroscope only (deg/s)
 * @param dev Pointer to MPU6050 device structure
 * @param gyro_x Pointer to store X angular velocity
 * @param gyro_y Pointer to store Y angular velocity
 * @param gyro_z Pointer to store Z angular velocity
 * @return OPRT_OK on success
 */
OPERATE_RET mpu6050_read_gyro(mpu6050_dev_t *dev, float *gyro_x, float *gyro_y, float *gyro_z);

/**
 * @brief Read temperature (Celsius)
 * @param dev Pointer to MPU6050 device structure
 * @param temp Pointer to store temperature
 * @return OPRT_OK on success
 */
OPERATE_RET mpu6050_read_temp(mpu6050_dev_t *dev, float *temp);

/**
 * @brief Set accelerometer range
 * @param dev Pointer to MPU6050 device structure
 * @param range Accelerometer range
 * @return OPRT_OK on success
 */
OPERATE_RET mpu6050_set_accel_range(mpu6050_dev_t *dev, mpu6050_accel_range_t range);

/**
 * @brief Set gyroscope range
 * @param dev Pointer to MPU6050 device structure
 * @param range Gyroscope range
 * @return OPRT_OK on success
 */
OPERATE_RET mpu6050_set_gyro_range(mpu6050_dev_t *dev, mpu6050_gyro_range_t range);

/**
 * @brief Software reset MPU6050
 * @param dev Pointer to MPU6050 device structure
 * @return OPRT_OK on success
 */
OPERATE_RET mpu6050_reset(mpu6050_dev_t *dev);

/**
 * @brief Initialize tap detection
 * @param state Pointer to tap state structure
 * @param threshold Acceleration change threshold (m/s^2).
 *        Typical values: 2.0 (sensitive) ~ 8.0 (firm tap only)
 *        For reference: gravity = 9.8 m/s^2
 * @param cooldown_ms Minimum interval between two taps (ms)
 *        Typical: 200~500ms to avoid double-trigger
 */
void mpu6050_tap_init(mpu6050_tap_state_t *state, float threshold, uint32_t cooldown_ms);

/**
 * @brief Check if a tap was detected (call periodically after mpu6050_read_data)
 * @param state Pointer to tap state structure
 * @param data Current sensor data from mpu6050_read_data()
 * @return TRUE if tap detected, FALSE otherwise
 *
 * Algorithm: computes the magnitude of acceleration change between
 * consecutive reads. If the delta exceeds the threshold (minus gravity
 * contribution), a tap is reported. Cooldown prevents repeated triggers.
 */
BOOL_T mpu6050_tap_detect(mpu6050_tap_state_t *state, mpu6050_data_t *data);

/**
 * @brief Initialize direction detection
 * @param state Pointer to direction state structure
 * @param threshold Min accel delta to report direction (m/s^2)
 *        Typical: 1.5 ~ 4.0. Lower = more sensitive.
 */
void mpu6050_dir_init(mpu6050_dir_state_t *state, float threshold);

/**
 * @brief Capture current accel as baseline (call when device is stationary)
 * @param state Pointer to direction state structure
 * @param data Current sensor data
 */
void mpu6050_dir_set_baseline(mpu6050_dir_state_t *state, mpu6050_data_t *data);

/**
 * @brief Get movement direction
 * @param state Pointer to direction state structure
 * @param data Current sensor data from mpu6050_read_data()
 * @return Direction enum (NONE if no significant movement)
 *
 * Reports the dominant axis of acceleration change relative to baseline.
 * MPU6050 flat on table (chip face up):
 *   RIGHT = +X, LEFT = -X, UP = +Y, DOWN = -Y
 *   UP_Z = +Z (lift off table), DOWN_Z = -Z (drop toward table)
 */
mpu6050_direction_t mpu6050_get_direction(mpu6050_dir_state_t *state, mpu6050_data_t *data);

/**
 * @brief Initialize shake detection
 * @param state Pointer to shake state structure
 * @param window_ms Time window to analyze (ms). Typical: 800~1500
 * @param sample_interval_ms Expected interval between calls to shake_detect (ms).
 *        Used to bound the analysis to only samples within the window.
 * @param min_crossings Min direction reversals to report shake. Typical: 4
 * @param min_amplitude Min peak-to-peak amplitude (m/s^2). Typical: 2.0~5.0
 * @param cooldown_ms Cooldown between shake reports (ms). Typical: 500~1000
 */
void mpu6050_shake_init(mpu6050_shake_state_t *state, uint32_t window_ms,
                        uint32_t sample_interval_ms,
                        uint8_t min_crossings, float min_amplitude, uint32_t cooldown_ms);

/**
 * @brief Check if device is being shaken
 * @param state Pointer to shake state structure
 * @param data Current sensor data from mpu6050_read_data()
 * @param result Pointer to store shake result (axis + intensity)
 * @return TRUE if shake detected, FALSE otherwise
 *
 * Algorithm: tracks acceleration history in a ring buffer, counts
 * zero-crossings of the delta (direction reversals). If enough crossings
 * and sufficient amplitude within the time window, reports shake.
 */
BOOL_T mpu6050_shake_detect(mpu6050_shake_state_t *state,
                            mpu6050_data_t *data,
                            mpu6050_shake_result_t *result);

#ifdef __cplusplus
}
#endif

#endif /* __MPU6050_H__ */
