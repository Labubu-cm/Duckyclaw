/**
 * @file sht31.h
 * @brief SHT31 temperature and humidity sensor driver for Tuya IoT projects.
 *
 * This file provides the driver interface for the SHT31 sensor, which is a digital
 * humidity and temperature sensor from Sensirion. It supports single-shot measurement
 * mode with CRC-8 data integrity checking.
 *
 * The SHT31 uses I2C interface with a fixed 7-bit address of 0x44 (when AD pin is
 * connected to GND). Communication follows standard I2C protocol with 16-bit command
 * codes and 6-byte data responses (Temperature MSB, LSB, CRC; Humidity MSB, LSB, CRC).
 *
 * Key features:
 * - Single-shot measurement mode (high repeatability)
 * - CRC-8 data integrity verification (polynomial 0x31)
 * - Soft reset capability
 * - Floating-point temperature (Celsius) and humidity (%RH) output
 *
 * @note This driver is designed for the ALIENTEK T5 MINI Board (T5-E1 platform).
 *       I2C pins: SCL = GPIO20, SDA = GPIO21.
 *
 * @reference Sensirion SHT3x-DIS Datasheet (www.sensirion.com)
 *
 * @copyright Copyright (c) 2021-2024 Tuya Inc. All Rights Reserved.
 *
 */

#ifndef __SHT31_H__
#define __SHT31_H__

#include "tuya_cloud_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/***********************************************************
*************************micro define***********************
***********************************************************/
/** @brief SHT31 I2C address when AD pin is connected to GND */
#define SHT31_I2C_ADDR      0x44

/** @brief Single-shot measurement command: high repeatability, clock stretching enabled */
#define SHT31_CMD_MEAS_SINGLE_H    0x2C06

/** @brief Soft reset command */
#define SHT31_CMD_SOFT_RESET       0x30A2

/***********************************************************
***********************function define**********************
***********************************************************/

/**
 * @brief Perform a soft reset of the SHT31 sensor.
 *
 * Sends the soft reset command (0x30A2) to reinitialize the sensor.
 * After reset, allow at least 1ms before sending further commands.
 *
 * @param[in] port I2C port number
 * @return OPRT_OK on success, others on error
 */
OPERATE_RET sht31_reset(int port);

/**
 * @brief Read temperature and humidity from SHT31 sensor in single-shot mode.
 *
 * Sends the single-shot measurement command (0x2C06, high repeatability),
 * waits for the measurement to complete (~15ms), reads the 6-byte response,
 * verifies CRC-8 checksums, and converts raw values to engineering units.
 *
 * Temperature conversion: T[°C] = -45 + 175 * (St / (2^16 - 1))
 * Humidity conversion:    RH[%] = 100 * (Srh / (2^16 - 1))
 *
 * @param[in]  port    I2C port number
 * @param[out] temp_c  Pointer to store temperature in degrees Celsius
 * @param[out] humi_rh Pointer to store relative humidity in percent
 * @return OPRT_OK on success, OPRT_CRC32_FAILED if CRC check fails,
 *         or other error codes on I2C communication failure
 */
OPERATE_RET sht31_read_temp_humi(int port, float *temp_c, float *humi_rh);

#ifdef __cplusplus
}
#endif

#endif /* __SHT31_H__ */
