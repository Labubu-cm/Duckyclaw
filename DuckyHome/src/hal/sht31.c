/**
 * @file sht31.c
 * @brief SHT31 temperature and humidity sensor driver implementation.
 *
 * This file provides the driver implementation for the SHT31 digital humidity and
 * temperature sensor from Sensirion. It uses the TuyaOpen I2C TKL API for communication
 * and implements CRC-8 data integrity verification per the Sensirion datasheet.
 *
 * Key implementation details:
 * - I2C address: 0x44 (AD pin = GND)
 * - Single-shot measurement mode with high repeatability (command 0x2C06)
 * - CRC-8 polynomial: x^8 + x^5 + x^4 + 1 (0x31), initial value 0xFF
 * - Temperature: T[°C] = -45 + 175 * (St / (2^16 - 1))
 * - Humidity:    RH[%] = 100 * (Srh / (2^16 - 1))
 * - Measurement time: ~15ms (high repeatability)
 *
 * @note This implementation follows the code style of the existing sht3x.c and sht4x.c
 *       drivers in this directory for consistency with the TuyaOpen SDK ecosystem.
 *
 * @reference Sensirion SHT3x-DIS Datasheet, Document SHT3x_Datasheet_digital.pdf
 *            https://sensirion.com/cn/products/catalog/SHT31-DIS-B
 *
 * @copyright Copyright (c) 2021-2024 Tuya Inc. All Rights Reserved.
 *
 */

#include "tuya_cloud_types.h"
#include "tal_api.h"
#include "tkl_output.h"
#include "tkl_i2c.h"

#include "sht31.h"

/***********************************************************
*************************micro define***********************
***********************************************************/
/** @brief CRC-8 check passed */
#define CRC_OK  (0)
/** @brief CRC-8 check failed */
#define CRC_ERR (-1)

/***********************************************************
***********************typedef define***********************
***********************************************************/

/***********************************************************
***********************variable define**********************
***********************************************************/

/***********************************************************
***********************function define**********************
***********************************************************/

/**
 * @brief Calculate CRC-8 checksum for SHT31 data verification.
 *
 * Uses the CRC-8 polynomial x^8 + x^5 + x^4 + 1 (0x31) with initial value 0xFF,
 * as specified in the Sensirion SHT3x-DIS datasheet.
 *
 * @param[in] data Pointer to the data buffer
 * @param[in] len  Number of bytes to calculate CRC over
 * @return 8-bit CRC value
 */
static uint8_t __sht31_get_crc8(const uint8_t *data, uint16_t len)
{
    uint8_t i;
    uint8_t crc = 0xFF;   /* CRC-8 initial value per Sensirion specification */

    while (len--) {
        crc ^= *data;

        for (i = 8; i > 0; --i) {
            if (crc & 0x80) {
                /* Polynomial: x^8 + x^5 + x^4 + 1 → 0x31 */
                crc = (crc << 1) ^ 0x31;
            } else {
                crc = (crc << 1);
            }
        }
        data++;
    }

    return crc;
}

/**
 * @brief Verify CRC-8 checksum of received SHT31 data.
 *
 * Compares the calculated CRC-8 value against the expected CRC byte received
 * from the sensor. Per the Sensirion datasheet, each 2-byte data word is
 * followed by a 1-byte CRC checksum.
 *
 * @param[in] data    Pointer to the 2-byte data block to verify
 * @param[in] len     Length of data block (must be 2)
 * @param[in] crc_val Expected CRC-8 value from sensor
 * @return CRC_OK (0) if valid, CRC_ERR (-1) if mismatch
 */
static int __sht31_check_crc8(const uint8_t *data, const uint16_t len, const uint8_t crc_val)
{
    if (__sht31_get_crc8(data, len) != crc_val) {
        return CRC_ERR;
    }
    return CRC_OK;
}

/**
 * @brief Read data from SHT31 sensor via I2C.
 *
 * Performs an I2C master receive operation from the SHT31 device.
 *
 * @param[in]  port I2C port number
 * @param[in]  len  Number of bytes to read
 * @param[out] data Buffer to store received data
 * @return OPRT_OK on success, others on I2C error
 */
static OPERATE_RET __sht31_read_data(const uint8_t port, const uint16_t len, uint8_t *data)
{
    return tkl_i2c_master_receive(port, SHT31_I2C_ADDR, data, len, FALSE);
}

/**
 * @brief Write a 16-bit command to the SHT31 sensor via I2C.
 *
 * SHT31 commands are 16-bit (2 bytes), sent MSB first over I2C.
 * Per the Sensirion datasheet, after sending a measurement command,
 * the sensor requires a measurement delay before data can be read.
 *
 * @param[in] port I2C port number
 * @param[in] cmd  16-bit command code (e.g., 0x2C06 for single-shot measurement)
 * @return OPRT_OK on success, others on I2C error
 */
static OPERATE_RET __sht31_write_cmd(const uint8_t port, const uint16_t cmd)
{
    uint8_t cmd_bytes[2];
    cmd_bytes[0] = (uint8_t)(cmd >> 8);       /* MSB first */
    cmd_bytes[1] = (uint8_t)(cmd & 0x00FF);   /* LSB second */

    return tkl_i2c_master_send(port, SHT31_I2C_ADDR, cmd_bytes, 2, FALSE);
}

/**
 * @brief Perform a soft reset of the SHT31 sensor.
 *
 * Sends the soft reset command (0x30A2) which reinitializes the sensor
 * to its power-on default state. After reset, the sensor requires at
 * least 1ms before accepting new commands.
 *
 * @param[in] port I2C port number
 * @return OPRT_OK on success, others on error
 */
OPERATE_RET sht31_reset(int port)
{
    OPERATE_RET ret = OPRT_OK;

    PR_DEBUG("[SHT31] Sending soft reset command (0x30A2)");

    ret = __sht31_write_cmd(port, SHT31_CMD_SOFT_RESET);
    if (ret != OPRT_OK) {
        PR_ERR("[SHT31] Soft reset command failed, err<%d>!", ret);
        return ret;
    }

    /* Per datasheet: allow at least 1ms after soft reset before further commands */
    tal_system_sleep(2);

    PR_DEBUG("[SHT31] Soft reset completed");
    return OPRT_OK;
}

/**
 * @brief Read temperature and humidity from SHT31 sensor (single-shot mode).
 *
 * Performs a complete single-shot measurement cycle:
 * 1. Sends measurement command 0x2C06 (high repeatability, clock stretching enabled)
 * 2. Waits 20ms for the measurement to complete (datasheet specifies ~15ms max)
 * 3. Reads 6-byte response: [Temp_MSB, Temp_LSB, Temp_CRC, Humi_MSB, Humi_LSB, Humi_CRC]
 * 4. Verifies CRC-8 checksums for both temperature and humidity data
 * 5. Converts raw sensor values to engineering units:
 *    - T[°C] = -45 + 175 * (St / 65535)
 *    - RH[%] = 100 * (Srh / 65535)
 *
 * @param[in]  port    I2C port number
 * @param[out] temp_c  Pointer to store temperature in degrees Celsius
 * @param[out] humi_rh Pointer to store relative humidity in percent (%RH)
 * @return OPRT_OK on success,
 *         OPRT_COM_ERROR on I2C communication error,
 *         OPRT_CRC32_FAILED if CRC-8 check fails
 */
OPERATE_RET sht31_read_temp_humi(int port, float *temp_c, float *humi_rh)
{
    uint8_t buf[6] = {0};
    OPERATE_RET ret = OPRT_OK;
    uint16_t raw_temp = 0;
    uint16_t raw_humi = 0;

    /* Step 1: Send single-shot measurement command (high repeatability) */
    ret = __sht31_write_cmd(port, SHT31_CMD_MEAS_SINGLE_H);
    if (ret != OPRT_OK) {
        PR_ERR("[SHT31] Write measurement command failed, err<%d>!", ret);
        return ret;
    }

    /* Step 2: Wait for measurement to complete.
     * Per Sensirion datasheet: high repeatability measurement takes ~15ms.
     * We use 20ms to provide adequate margin. */
    tal_system_sleep(20);

    /* Step 3: Read 6 bytes of sensor data.
     * Data format (per Sensirion datasheet Section 4.4):
     *   Byte 0-1: Temperature raw value (MSB, LSB)
     *   Byte 2:   CRC-8 checksum for temperature
     *   Byte 3-4: Humidity raw value (MSB, LSB)
     *   Byte 5:   CRC-8 checksum for humidity */
    ret = __sht31_read_data(port, 6, buf);
    if (ret != OPRT_OK) {
        PR_ERR("[SHT31] Read data failed, err<%d>!", ret);
        return ret;
    }

    /* Step 4: Verify CRC-8 checksums.
     * Per Sensirion datasheet: CRC covers the 2 data bytes preceding it. */
    if (CRC_ERR == __sht31_check_crc8(buf, 2, buf[2])) {
        PR_ERR("[SHT31] Temperature data CRC-8 check failed!");
        return OPRT_CRC32_FAILED;
    }

    if (CRC_ERR == __sht31_check_crc8(buf + 3, 2, buf[5])) {
        PR_ERR("[SHT31] Humidity data CRC-8 check failed!");
        return OPRT_CRC32_FAILED;
    }

    /* Step 5: Convert raw values to engineering units.
     * Temperature: T[°C] = -45 + 175 * (St / (2^16 - 1))
     *   Where St is the raw 16-bit temperature value.
     *   Range: -45°C to +130°C
     *
     * Humidity: RH[%] = 100 * (Srh / (2^16 - 1))
     *   Where Srh is the raw 16-bit humidity value.
     *   Range: 0% to 100% RH */
    raw_temp = ((uint16_t)buf[0] << 8) | buf[1];
    raw_humi = ((uint16_t)buf[3] << 8) | buf[4];

    *temp_c = -45.0f + 175.0f * ((float)raw_temp / 65535.0f);
    *humi_rh = 100.0f * ((float)raw_humi / 65535.0f);

    return OPRT_OK;
}
