/**
 * @file mpu6050.c
 * @brief MPU6050 6-axis IMU driver implementation using TuyaOpen I2C HAL
 *
 * @copyright Copyright (c) 2021-2025 Tuya Inc. All Rights Reserved.
 */

#include <stdint.h>
#include <math.h>

#include "mpu6050.h"
#include "tkl_i2c.h"
#include "tkl_pinmux.h"
#include "tkl_system.h"
#include "tal_system.h"
#include "tal_log.h"

/***********************************************************
************************macro define************************
***********************************************************/

#define GRAVITY_EARTH   9.80665f

/***********************************************************
***********************static function***********************
***********************************************************/

/**
 * @brief Write one byte to MPU6050 register
 */
static OPERATE_RET __mpu6050_write_reg(mpu6050_dev_t *dev, uint8_t reg, uint8_t val)
{
    uint8_t buf[2] = { reg, val };
    OPERATE_RET ret = tkl_i2c_master_send(dev->i2c_port, dev->i2c_addr, buf, 2, TRUE);
    if (ret != OPRT_OK) {
        PR_ERR("MPU6050 write reg 0x%02X fail: %d", reg, ret);
    }
    return ret;
}

/**
 * @brief Read one byte from MPU6050 register
 */
static OPERATE_RET __mpu6050_read_reg(mpu6050_dev_t *dev, uint8_t reg, uint8_t *val)
{
    OPERATE_RET ret;

    ret = tkl_i2c_master_send(dev->i2c_port, dev->i2c_addr, &reg, 1, FALSE);
    if (ret != OPRT_OK) {
        PR_ERR("MPU6050 send reg 0x%02X fail: %d", reg, ret);
        return ret;
    }

    ret = tkl_i2c_master_receive(dev->i2c_port, dev->i2c_addr, val, 1, TRUE);
    if (ret != OPRT_OK) {
        PR_ERR("MPU6050 read reg 0x%02X fail: %d", reg, ret);
    }
    return ret;
}

/**
 * @brief Read multiple bytes from MPU6050 registers
 */
static OPERATE_RET __mpu6050_read_regs(mpu6050_dev_t *dev, uint8_t reg, uint8_t *buf, uint8_t len)
{
    OPERATE_RET ret;

    ret = tkl_i2c_master_send(dev->i2c_port, dev->i2c_addr, &reg, 1, FALSE);
    if (ret != OPRT_OK) {
        PR_ERR("MPU6050 send reg 0x%02X fail: %d", reg, ret);
        return ret;
    }

    ret = tkl_i2c_master_receive(dev->i2c_port, dev->i2c_addr, buf, len, TRUE);
    if (ret != OPRT_OK) {
        PR_ERR("MPU6050 read regs fail: %d", ret);
    }
    return ret;
}

/**
 * @brief Convert raw accel value to m/s^2
 */
static float __raw_to_accel(int16_t raw, uint8_t range_cfg)
{
    float lsb_per_g;
    switch (range_cfg) {
        case MPU6050_ACCEL_RANGE_2G:  lsb_per_g = 16384.0f; break;
        case MPU6050_ACCEL_RANGE_4G:  lsb_per_g = 8192.0f;  break;
        case MPU6050_ACCEL_RANGE_8G:  lsb_per_g = 4096.0f;  break;
        case MPU6050_ACCEL_RANGE_16G: lsb_per_g = 2048.0f;  break;
        default:                      lsb_per_g = 16384.0f;  break;
    }
    return ((float)raw / lsb_per_g) * GRAVITY_EARTH;
}

/**
 * @brief Convert raw gyro value to deg/s
 */
static float __raw_to_gyro(int16_t raw, uint8_t range_cfg)
{
    float lsb_per_dps;
    switch (range_cfg) {
        case MPU6050_GYRO_RANGE_250DPS:  lsb_per_dps = 131.0f;  break;
        case MPU6050_GYRO_RANGE_500DPS:  lsb_per_dps = 65.5f;   break;
        case MPU6050_GYRO_RANGE_1000DPS: lsb_per_dps = 32.8f;   break;
        case MPU6050_GYRO_RANGE_2000DPS: lsb_per_dps = 16.4f;   break;
        default:                         lsb_per_dps = 131.0f;  break;
    }
    return (float)raw / lsb_per_dps;
}

/**
 * @brief Convert raw temperature to Celsius
 */
static float __raw_to_temp(int16_t raw)
{
    /* MPU6050 temperature formula: Temp = raw/340.0 + 36.53 */
    return (float)raw / 340.0f + 36.53f;
}

/***********************************************************
***********************function define**********************
***********************************************************/

OPERATE_RET mpu6050_init(mpu6050_dev_t *dev)
{
    OPERATE_RET ret;
    uint8_t who = 0;

    if (!dev) {
        return OPRT_INVALID_PARM;
    }

    PR_NOTICE("MPU6050: init on I2C port %d, addr 0x%02X", dev->i2c_port, dev->i2c_addr);

    /* I2C should already be initialized by caller with pinmux configured */

    /* Wait for MPU6050 to be ready after power-up */
    tal_system_sleep(100);

    /* Reset device */
    ret = __mpu6050_write_reg(dev, MPU6050_REG_PWR_MGMT_1, 0x80);
    if (ret != OPRT_OK) {
        PR_ERR("MPU6050: reset write fail");
        return ret;
    }
    tal_system_sleep(100);

    /* Wake up: clear sleep bit, set clock to PLL with X gyro ref */
    ret = __mpu6050_write_reg(dev, MPU6050_REG_PWR_MGMT_1, MPU6050_CLK_PLL_X_GYRO);
    if (ret != OPRT_OK) {
        PR_ERR("MPU6050: wake up fail");
        return ret;
    }
    tal_system_sleep(10);

    /* Verify WHO_AM_I */
    ret = mpu6050_read_who_am_i(dev, &who);
    if (ret != OPRT_OK) {
        PR_ERR("MPU6050: WHO_AM_I read fail");
        return ret;
    }
    if (who != MPU6050_I2C_ADDR) {
        PR_WARN("MPU6050: unexpected WHO_AM_I = 0x%02X (expected 0x%02X) — "
                "possibly a compatible clone, continuing anyway", who, MPU6050_I2C_ADDR);
        /* Non-fatal: some compatible chips (e.g. ICM series) have different IDs
         * but identical register maps. We carry on with init. */
    } else {
        PR_NOTICE("MPU6050: WHO_AM_I = 0x%02X OK", who);
    }

    /* Set DLPF config */
    ret = __mpu6050_write_reg(dev, MPU6050_REG_CONFIG, dev->dlpf_cfg & 0x07);
    if (ret != OPRT_OK) return ret;

    /* Set sample rate divider: Sample Rate = Gyro Output Rate / (1 + div)
     * Gyro Output Rate = 1kHz when DLPF is enabled (dlpf_cfg != 0 or 7) */
    ret = __mpu6050_write_reg(dev, MPU6050_REG_SMPLRT_DIV, dev->sample_rate_div);
    if (ret != OPRT_OK) return ret;

    /* Set gyroscope range */
    ret = __mpu6050_write_reg(dev, MPU6050_REG_GYRO_CONFIG, dev->gyro_range & 0x18);
    if (ret != OPRT_OK) return ret;

    /* Set accelerometer range */
    ret = __mpu6050_write_reg(dev, MPU6050_REG_ACCEL_CONFIG, dev->accel_range & 0x18);
    if (ret != OPRT_OK) return ret;

    /* Disable sleep again (already done above, but be safe) */
    ret = __mpu6050_write_reg(dev, MPU6050_REG_PWR_MGMT_1, MPU6050_CLK_PLL_X_GYRO);
    if (ret != OPRT_OK) return ret;

    dev->initialized = TRUE;
    PR_NOTICE("MPU6050: init done (accel=%d, gyro=%d, dlpf=%d, rate_div=%d)",
              dev->accel_range, dev->gyro_range, dev->dlpf_cfg, dev->sample_rate_div);

    return OPRT_OK;
}

OPERATE_RET mpu6050_deinit(mpu6050_dev_t *dev)
{
    if (!dev || !dev->initialized) {
        return OPRT_INVALID_PARM;
    }

    /* Enter sleep mode */
    __mpu6050_write_reg(dev, MPU6050_REG_PWR_MGMT_1, 0x40);
    dev->initialized = FALSE;

    return OPRT_OK;
}

OPERATE_RET mpu6050_read_who_am_i(mpu6050_dev_t *dev, uint8_t *who)
{
    if (!dev || !who) {
        return OPRT_INVALID_PARM;
    }
    return __mpu6050_read_reg(dev, MPU6050_REG_WHO_AM_I, who);
}

OPERATE_RET mpu6050_read_raw(mpu6050_dev_t *dev, mpu6050_raw_data_t *raw)
{
    uint8_t buf[14]; /* All 14 data registers in one burst read */
    OPERATE_RET ret;

    if (!dev || !raw || !dev->initialized) {
        return OPRT_INVALID_PARM;
    }

    /* Burst read from ACCEL_XOUT_H (0x3B) through GYRO_ZOUT_L (0x48) */
    ret = __mpu6050_read_regs(dev, MPU6050_REG_ACCEL_XOUT_H, buf, 14);
    if (ret != OPRT_OK) {
        return ret;
    }

    /* Big-endian: high byte first */
    raw->acc_x   = (int16_t)((buf[0] << 8) | buf[1]);
    raw->acc_y   = (int16_t)((buf[2] << 8) | buf[3]);
    raw->acc_z   = (int16_t)((buf[4] << 8) | buf[5]);
    raw->temp    = (int16_t)((buf[6] << 8) | buf[7]);
    raw->gyro_x  = (int16_t)((buf[8] << 8) | buf[9]);
    raw->gyro_y  = (int16_t)((buf[10] << 8) | buf[11]);
    raw->gyro_z  = (int16_t)((buf[12] << 8) | buf[13]);

    return OPRT_OK;
}

OPERATE_RET mpu6050_read_data(mpu6050_dev_t *dev, mpu6050_data_t *data)
{
    mpu6050_raw_data_t raw;
    OPERATE_RET ret;

    if (!dev || !data || !dev->initialized) {
        return OPRT_INVALID_PARM;
    }

    ret = mpu6050_read_raw(dev, &raw);
    if (ret != OPRT_OK) {
        return ret;
    }

    data->acc_x  = __raw_to_accel(raw.acc_x, dev->accel_range);
    data->acc_y  = __raw_to_accel(raw.acc_y, dev->accel_range);
    data->acc_z  = __raw_to_accel(raw.acc_z, dev->accel_range);
    data->gyro_x = __raw_to_gyro(raw.gyro_x, dev->gyro_range);
    data->gyro_y = __raw_to_gyro(raw.gyro_y, dev->gyro_range);
    data->gyro_z = __raw_to_gyro(raw.gyro_z, dev->gyro_range);
    data->temp   = __raw_to_temp(raw.temp);

    return OPRT_OK;
}

OPERATE_RET mpu6050_read_accel(mpu6050_dev_t *dev, float *acc_x, float *acc_y, float *acc_z)
{
    mpu6050_raw_data_t raw;
    OPERATE_RET ret;

    if (!dev || !acc_x || !acc_y || !acc_z || !dev->initialized) {
        return OPRT_INVALID_PARM;
    }

    ret = mpu6050_read_raw(dev, &raw);
    if (ret != OPRT_OK) {
        return ret;
    }

    *acc_x = __raw_to_accel(raw.acc_x, dev->accel_range);
    *acc_y = __raw_to_accel(raw.acc_y, dev->accel_range);
    *acc_z = __raw_to_accel(raw.acc_z, dev->accel_range);

    return OPRT_OK;
}

OPERATE_RET mpu6050_read_gyro(mpu6050_dev_t *dev, float *gyro_x, float *gyro_y, float *gyro_z)
{
    mpu6050_raw_data_t raw;
    OPERATE_RET ret;

    if (!dev || !gyro_x || !gyro_y || !gyro_z || !dev->initialized) {
        return OPRT_INVALID_PARM;
    }

    ret = mpu6050_read_raw(dev, &raw);
    if (ret != OPRT_OK) {
        return ret;
    }

    *gyro_x = __raw_to_gyro(raw.gyro_x, dev->gyro_range);
    *gyro_y = __raw_to_gyro(raw.gyro_y, dev->gyro_range);
    *gyro_z = __raw_to_gyro(raw.gyro_z, dev->gyro_range);

    return OPRT_OK;
}

OPERATE_RET mpu6050_read_temp(mpu6050_dev_t *dev, float *temp)
{
    uint8_t buf[2];
    int16_t raw_temp;
    OPERATE_RET ret;

    if (!dev || !temp || !dev->initialized) {
        return OPRT_INVALID_PARM;
    }

    ret = __mpu6050_read_regs(dev, MPU6050_REG_TEMP_OUT_H, buf, 2);
    if (ret != OPRT_OK) {
        return ret;
    }

    raw_temp = (int16_t)((buf[0] << 8) | buf[1]);
    *temp = __raw_to_temp(raw_temp);

    return OPRT_OK;
}

OPERATE_RET mpu6050_set_accel_range(mpu6050_dev_t *dev, mpu6050_accel_range_t range)
{
    OPERATE_RET ret;

    if (!dev || !dev->initialized) {
        return OPRT_INVALID_PARM;
    }

    ret = __mpu6050_write_reg(dev, MPU6050_REG_ACCEL_CONFIG, (uint8_t)range & 0x18);
    if (ret == OPRT_OK) {
        dev->accel_range = range;
    }
    return ret;
}

OPERATE_RET mpu6050_set_gyro_range(mpu6050_dev_t *dev, mpu6050_gyro_range_t range)
{
    OPERATE_RET ret;

    if (!dev || !dev->initialized) {
        return OPRT_INVALID_PARM;
    }

    ret = __mpu6050_write_reg(dev, MPU6050_REG_GYRO_CONFIG, (uint8_t)range & 0x18);
    if (ret == OPRT_OK) {
        dev->gyro_range = range;
    }
    return ret;
}

OPERATE_RET mpu6050_reset(mpu6050_dev_t *dev)
{
    if (!dev) {
        return OPRT_INVALID_PARM;
    }

    OPERATE_RET ret = __mpu6050_write_reg(dev, MPU6050_REG_PWR_MGMT_1, 0x80);
    if (ret == OPRT_OK) {
        dev->initialized = FALSE;
        tal_system_sleep(100);
    }
    return ret;
}

void mpu6050_tap_init(mpu6050_tap_state_t *state, float threshold, uint32_t cooldown_ms)
{
    if (!state) {
        return;
    }

    state->prev_acc_x   = 0.0f;
    state->prev_acc_y   = 0.0f;
    state->prev_acc_z   = 0.0f;
    state->threshold     = threshold;
    state->cooldown_ms   = cooldown_ms;
    state->last_tap_tick = 0;
    state->prev_valid    = FALSE;
}

BOOL_T mpu6050_tap_detect(mpu6050_tap_state_t *state, mpu6050_data_t *data)
{
    float dx, dy, dz, delta;
    uint32_t now_tick;

    if (!state || !data) {
        return FALSE;
    }

    /* First call: just store baseline, no detection possible */
    if (!state->prev_valid) {
        state->prev_acc_x = data->acc_x;
        state->prev_acc_y = data->acc_y;
        state->prev_acc_z = data->acc_z;
        state->prev_valid = TRUE;
        return FALSE;
    }

    /* Compute acceleration change */
    dx = data->acc_x - state->prev_acc_x;
    dy = data->acc_y - state->prev_acc_y;
    dz = data->acc_z - state->prev_acc_z;
    delta = sqrtf(dx * dx + dy * dy + dz * dz);

    /* Update previous values */
    state->prev_acc_x = data->acc_x;
    state->prev_acc_y = data->acc_y;
    state->prev_acc_z = data->acc_z;

    /* Check threshold */
    if (delta < state->threshold) {
        return FALSE;
    }

    /* Check cooldown */
    now_tick = tal_system_get_millisecond();
    if ((now_tick - state->last_tap_tick) < state->cooldown_ms) {
        return FALSE;
    }

    state->last_tap_tick = now_tick;
    PR_DEBUG("TAP detected! delta=%.2f m/s^2", delta);
    return TRUE;
}

/***********************************************************
********************* Direction Detection *******************
***********************************************************/

void mpu6050_dir_init(mpu6050_dir_state_t *state, float threshold)
{
    if (!state) {
        return;
    }
    state->baseline_acc_x = 0.0f;
    state->baseline_acc_y = 0.0f;
    state->baseline_acc_z = 0.0f;
    state->threshold       = threshold;
    state->alpha           = 0.003f;  /* ~23 s half-life at 20 Hz polling */
    state->baseline_valid  = FALSE;
}

void mpu6050_dir_set_baseline(mpu6050_dir_state_t *state, mpu6050_data_t *data)
{
    if (!state || !data) {
        return;
    }
    state->baseline_acc_x = data->acc_x;
    state->baseline_acc_y = data->acc_y;
    state->baseline_acc_z = data->acc_z;
    state->baseline_valid = TRUE;
}

mpu6050_direction_t mpu6050_get_direction(mpu6050_dir_state_t *state, mpu6050_data_t *data)
{
    float dx, dy, dz;
    float abs_dx, abs_dy, abs_dz;
    mpu6050_direction_t result;

    if (!state || !data) {
        return MPU6050_DIR_NONE;
    }

    /* Auto-capture baseline on first call */
    if (!state->baseline_valid) {
        mpu6050_dir_set_baseline(state, data);
        return MPU6050_DIR_NONE;
    }

    /* Compute delta from baseline */
    dx = data->acc_x - state->baseline_acc_x;
    dy = data->acc_y - state->baseline_acc_y;
    dz = data->acc_z - state->baseline_acc_z;

    abs_dx = fabsf(dx);
    abs_dy = fabsf(dy);
    abs_dz = fabsf(dz);

    /* Find dominant axis */
    if (abs_dx > abs_dy && abs_dx > abs_dz) {
        if (abs_dx < state->threshold) {
            result = MPU6050_DIR_NONE;
        } else {
            result = (dx > 0) ? MPU6050_DIR_RIGHT : MPU6050_DIR_LEFT;
        }
    } else if (abs_dy > abs_dx && abs_dy > abs_dz) {
        if (abs_dy < state->threshold) {
            result = MPU6050_DIR_NONE;
        } else {
            result = (dy > 0) ? MPU6050_DIR_UP : MPU6050_DIR_DOWN;
        }
    } else if (abs_dz > abs_dx && abs_dz > abs_dy) {
        /* Z-axis dominant: lift/drop (board horizontal, Z perpendicular to surface) */
        if (abs_dz < state->threshold) {
            result = MPU6050_DIR_NONE;
        } else {
            result = (dz > 0) ? MPU6050_DIR_UP_Z : MPU6050_DIR_DOWN_Z;
        }
    } else {
        result = MPU6050_DIR_NONE;
    }

    /* B3: Slow EMA drift of baseline when device is at rest (no direction).
     * This prevents temperature drift and slow attitude changes from
     * permanently degrading detection sensitivity over time.
     * During active movement (result != NONE) the baseline stays frozen. */
    if (result == MPU6050_DIR_NONE && state->alpha > 0.0f) {
        float a = state->alpha;
        state->baseline_acc_x = a * data->acc_x + (1.0f - a) * state->baseline_acc_x;
        state->baseline_acc_y = a * data->acc_y + (1.0f - a) * state->baseline_acc_y;
        state->baseline_acc_z = a * data->acc_z + (1.0f - a) * state->baseline_acc_z;
    }

    return result;
}

/***********************************************************
********************** Shake Detection *********************
***********************************************************/

void mpu6050_shake_init(mpu6050_shake_state_t *state, uint32_t window_ms,
                        uint32_t sample_interval_ms,
                        uint8_t min_crossings, float min_amplitude, uint32_t cooldown_ms)
{
    if (!state) {
        return;
    }
    memset(state, 0, sizeof(mpu6050_shake_state_t));
    state->window_ms          = window_ms;
    state->sample_interval_ms  = sample_interval_ms;
    state->min_crossings       = min_crossings;
    state->min_amplitude       = min_amplitude;
    state->cooldown_ms         = cooldown_ms;
}

BOOL_T mpu6050_shake_detect(mpu6050_shake_state_t *state,
                            mpu6050_data_t *data,
                            mpu6050_shake_result_t *result)
{
    uint8_t  idx;
    uint8_t  crossings_x, crossings_y, crossings_z;
    float    min_x, max_x, min_y, max_y, min_z, max_z;
    float    range_x, range_y, range_z;
    float    prev_dx, prev_dy, prev_dz, cur_dx, cur_dy, cur_dz;
    uint32_t now_tick;
    mpu6050_shake_axis_t dominant_axis;
    float    dominant_range;
    /* Window analysis locals */
    uint8_t  samples_in_window, window_start, si;
    float    prev_acc_x, prev_acc_y, prev_acc_z;

    if (!state || !data || !result) {
        return FALSE;
    }

    now_tick = tal_system_get_millisecond();

    /* Rate limit: don't sample faster than every 10ms */
    if ((now_tick - state->last_sample_tick) < 10) {
        return FALSE;
    }
    state->last_sample_tick = now_tick;

    /* Write to ring buffer */
    idx = state->buf_idx;
    state->buf_x[idx] = data->acc_x;
    state->buf_y[idx] = data->acc_y;
    state->buf_z[idx] = data->acc_z;
    state->buf_idx = (idx + 1) % MPU6050_SHAKE_BUF_SIZE;
    if (state->buf_count < MPU6050_SHAKE_BUF_SIZE) {
        state->buf_count++;
    }

    /* Need at least 6 samples to detect shake */
    if (state->buf_count < 6) {
        return FALSE;
    }

    /* Check cooldown */
    if ((now_tick - state->last_shake_tick) < state->cooldown_ms) {
        return FALSE;
    }

    /* ——— Analysis ———
     * Only consider samples within the configured time window.
     * With uniform polling at sample_interval_ms we translate the
     * ms window into a sample count.  The ring buffer is walked in
     * time order (oldest first, newest last). */

    /* How many samples fit in the window? */
    if (state->sample_interval_ms > 0) {
        samples_in_window = (uint8_t)(state->window_ms / state->sample_interval_ms) + 1;
        if (samples_in_window > MPU6050_SHAKE_BUF_SIZE)
            samples_in_window = MPU6050_SHAKE_BUF_SIZE;
    } else {
        samples_in_window = state->buf_count;
    }
    if (samples_in_window > state->buf_count)
        samples_in_window = state->buf_count;
    if (samples_in_window < 2)
        return FALSE;

    /* Find the ring-buffer index of the oldest sample to include.
     * When full  (buf_count == BUF_SIZE): oldest = buf_idx
     * When !full                           : oldest = 0       */
    if (state->buf_count == MPU6050_SHAKE_BUF_SIZE) {
        window_start = state->buf_idx;  /* oldest entry */
    } else {
        window_start = 0;
    }
    /* Skip the first (buf_count - samples_in_window) ancient entries */
    window_start = (uint8_t)(window_start + (state->buf_count - samples_in_window))
                   % MPU6050_SHAKE_BUF_SIZE;

    crossings_x = 0;
    crossings_y = 0;
    crossings_z = 0;

    /* Seed from the first (oldest) sample in the window */
    {
        float ax = state->buf_x[window_start];
        float ay = state->buf_y[window_start];
        float az = state->buf_z[window_start];
        min_x = max_x = ax;
        min_y = max_y = ay;
        min_z = max_z = az;
        prev_acc_x = ax;
        prev_acc_y = ay;
        prev_acc_z = az;
    }

    prev_dx = 0;
    prev_dy = 0;
    prev_dz = 0;

    for (si = 1; si < samples_in_window; si++) {
        uint8_t cur = (uint8_t)(window_start + si) % MPU6050_SHAKE_BUF_SIZE;
        float   ax  = state->buf_x[cur];
        float   ay  = state->buf_y[cur];
        float   az  = state->buf_z[cur];

        /* Min/max for peak-to-peak amplitude */
        if (ax < min_x) min_x = ax;
        if (ax > max_x) max_x = ax;
        if (ay < min_y) min_y = ay;
        if (ay > max_y) max_y = ay;
        if (az < min_z) min_z = az;
        if (az > max_z) max_z = az;

        /* Deltas between consecutive samples */
        cur_dx = ax - prev_acc_x;
        cur_dy = ay - prev_acc_y;
        cur_dz = az - prev_acc_z;
        prev_acc_x = ax;
        prev_acc_y = ay;
        prev_acc_z = az;

        /* Count direction reversals (zero-crossings of delta) */
        if ((prev_dx > 0.1f && cur_dx < -0.1f) || (prev_dx < -0.1f && cur_dx > 0.1f)) {
            crossings_x++;
        }
        if ((prev_dy > 0.1f && cur_dy < -0.1f) || (prev_dy < -0.1f && cur_dy > 0.1f)) {
            crossings_y++;
        }
        if ((prev_dz > 0.1f && cur_dz < -0.1f) || (prev_dz < -0.1f && cur_dz > 0.1f)) {
            crossings_z++;
        }
        prev_dx = cur_dx;
        prev_dy = cur_dy;
        prev_dz = cur_dz;
    }

    /* Compute peak-to-peak amplitude */
    range_x = max_x - min_x;
    range_y = max_y - min_y;
    range_z = max_z - min_z;

    /* Find dominant shake axis */
    dominant_axis = MPU6050_SHAKE_NONE;
    dominant_range = 0;
    if (crossings_x >= state->min_crossings && range_x >= state->min_amplitude) {
        if (range_x > dominant_range) {
            dominant_axis = MPU6050_SHAKE_X;
            dominant_range = range_x;
        }
    }
    if (crossings_y >= state->min_crossings && range_y >= state->min_amplitude) {
        if (range_y > dominant_range) {
            dominant_axis = MPU6050_SHAKE_Y;
            dominant_range = range_y;
        }
    }
    if (crossings_z >= state->min_crossings && range_z >= state->min_amplitude) {
        if (range_z > dominant_range) {
            dominant_axis = MPU6050_SHAKE_Z;
            dominant_range = range_z;
        }
    }

    if (dominant_axis == MPU6050_SHAKE_NONE) {
        return FALSE;
    }

    /* Shake detected */
    state->last_shake_tick = now_tick;
    result->axis      = dominant_axis;
    result->intensity  = dominant_range;

    PR_DEBUG("SHAKE axis=%d crossings=%d/%d/%d range=%.1f/%.1f/%.1f",
             dominant_axis, crossings_x, crossings_y, crossings_z,
             range_x, range_y, range_z);
    return TRUE;
}
