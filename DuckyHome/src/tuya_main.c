/**
 * @file tuya_main.c
 * @brief Implements main audio functionality for IoT device
 *
 * This source file provides the implementation of the main audio functionalities
 * required for an IoT device. It includes functionality for audio processing,
 * device initialization, event handling, and network communication. The
 * implementation supports audio volume control, data point processing, and
 * interaction with the Tuya IoT platform. This file is essential for developers
 * working on IoT applications that require audio capabilities and integration
 * with the Tuya IoT ecosystem.
 *
 * @copyright Copyright (c) 2021-2025 Tuya Inc. All Rights Reserved.
 *
 */

#include "tuya_cloud_types.h"

#include <assert.h>
#include <stdio.h>
#include <stdbool.h>
#include "cJSON.h"
#include "tal_api.h"
#include "tuya_config.h"
#include "tuya_iot.h"
#include "tuya_iot_dp.h"
#include "netmgr.h"
#include "tkl_output.h"
#include "tal_cli.h"
#include "tuya_authorize.h"
#if defined(ENABLE_WIFI) && (ENABLE_WIFI == 1)
#include "netconn_wifi.h"
#else
// Stub WiFi functions for non-WiFi platforms (e.g., Ubuntu with wired)
#include "tkl_wifi_stub.h"
#endif
#if defined(ENABLE_WIRED) && (ENABLE_WIRED == 1)
#include "netconn_wired.h"
#endif
#if defined(ENABLE_LIBLWIP) && (ENABLE_LIBLWIP == 1)
#include "lwip_init.h"
#endif

#include "board_com_api.h"

#include "tal_sw_timer.h"
#include "tkl_i2c.h"
#include "tkl_pinmux.h"
#include "sht31.h"
#include "tuya_weather.h"

#include "app_chat_bot.h"
#if defined(ENABLE_CHAT_DISPLAY2) && (ENABLE_CHAT_DISPLAY2 == 1)
#include "app_display.h"
#else
#include "app_display_simple.h"
#endif
#include "reset_netcfg.h"

#if defined(ENABLE_DUCKYCLAW_AGENT) && (ENABLE_DUCKYCLAW_AGENT == 1)
#include "tool_weather.h"
#include "sys_bus.h"
#include "app_im.h"
#endif

#if defined(ENABLE_MULTI_ROLE_WAKEUP) && (ENABLE_MULTI_ROLE_WAKEUP == 1)
#include "role_wakeup_uart.h"
#endif

/* One-shot factory reset after flashing. Change the marker value when another
 * forced provisioning cycle is required; this avoids a reset loop. */
#define FORCE_RESET_NETCFG        1
#define FORCE_RESET_NETCFG_MARKER "netcfg_once_20260715_01"

#if defined(ENABLE_COMP_AI_DISPLAY) && (ENABLE_COMP_AI_DISPLAY == 1)
extern OPERATE_RET ai_chat_ui_init(void);

#if defined(ENABLE_AI_CHAT_CUSTOM_UI) && (ENABLE_AI_CHAT_CUSTOM_UI == 1) && \
    (!defined(ENABLE_CHAT_DISPLAY2) || (ENABLE_CHAT_DISPLAY2 != 1))
#include "app_ui.h"
#endif
#endif

#if defined(ENABLE_BATTERY) && (ENABLE_BATTERY == 1)
#include "app_battery.h"
#endif

#if defined(ENABLE_QRCODE) && (ENABLE_QRCODE == 1)
#include "qrencode_print.h"
#endif

/* Tuya device handle */
tuya_iot_client_t ai_client;

/* Tuya license information (uuid authkey) */
tuya_iot_license_t license;

#ifndef PROJECT_VERSION
#define PROJECT_VERSION "1.0.0"
#endif

#define DPID_VOLUME 3

/***********************************************************
******************* SHT31 sensor config ********************
***********************************************************/
#define SHT31_I2C_PORT            0            /* I2C0 port — GPIO20/21 mapped to I2C0 on T5 */
#define SHT31_SCL_PIN             TUYA_GPIO_NUM_20
#define SHT31_SDA_PIN             TUYA_GPIO_NUM_21
#define SHT31_READ_INTERVAL_MS    1800000      /* Sensor reading interval: 30 min */

static TIMER_ID sg_sht31_timer_id = NULL;
static float    sg_sht31_temp     = 0.0f;
static float    sg_sht31_humi     = 0.0f;
static bool     sg_sht31_valid    = false;

/***********************************************************
**************** SHT31 sensor timer callback ****************
***********************************************************/

/**
 * @brief SHT31 sensor reading timer callback (1000ms periodic).
 *
 * Reads temperature and humidity from SHT31 sensor via I2C,
 * then sends the data to the display subsystem for UI update.
 * When sensor data is invalid, sends "--" placeholder state.
 *
 * @param[in] timer_id Timer ID (unused)
 * @param[in] arg      User argument (unused)
 */
static void __sht31_timer_cb(TIMER_ID timer_id, void *arg)
{
    OPERATE_RET op_ret = OPRT_OK;

    op_ret = sht31_read_temp_humi(SHT31_I2C_PORT, &sg_sht31_temp, &sg_sht31_humi);
    if (op_ret == OPRT_OK) {
        sg_sht31_valid = true;
        PR_INFO("[SHT31] temp:%.1f C, humi:%.1f %%", sg_sht31_temp, sg_sht31_humi);
    } else {
        sg_sht31_valid = false;
        PR_ERR("[SHT31] sensor read fail, err<%d>!", op_ret);
    }

#if defined(ENABLE_CHAT_DISPLAY2) && (ENABLE_CHAT_DISPLAY2 == 1)
    /* Send sensor data to display system via message queue.
     * Format: "T:<temp*10> H:<humi*10> V:<valid>" all integers to avoid float parsing */
    {
        char sensor_msg[64];
        int temp_int = (int)(sg_sht31_temp * 10.0f);
        int humi_int = (int)(sg_sht31_humi * 10.0f);
        snprintf(sensor_msg, sizeof(sensor_msg), "T:%d H:%d V:%d",
                 temp_int, humi_int, sg_sht31_valid ? 1 : 0);
        app_display_send_msg(TY_DISPLAY_TP_SENSOR, (uint8_t *)sensor_msg, strlen(sensor_msg));
    }
#endif
}

/***********************************************************
*************** Weather data config & timer ****************
***********************************************************/
#define WEATHER_READ_INTERVAL_MS    (30 * 60 * 1000)  /* 30 min */

static TIMER_ID sg_weather_timer_id = NULL;

static void __weather_fetch(void)
{
    WEATHER_CURRENT_CONDITIONS_T cond = {0};

    if (!tuya_weather_allow_update()) {
        return;
    }

    if (OPRT_OK == tuya_weather_get_current_conditions(&cond)) {
        PR_INFO("[WEATHER] code:%d temp:%d humi:%d", cond.weather, cond.temp, cond.humi);
#if defined(ENABLE_DUCKYCLAW_AGENT) && (ENABLE_DUCKYCLAW_AGENT == 1)
        weather_update_cache(&cond);
#endif
#if defined(ENABLE_CHAT_DISPLAY2) && (ENABLE_CHAT_DISPLAY2 == 1)
        {
            char weather_msg[32];
            snprintf(weather_msg, sizeof(weather_msg), "W:%d", cond.weather);
            app_display_send_msg(TY_DISPLAY_TP_WEATHER, (uint8_t *)weather_msg, strlen(weather_msg));
        }
#endif
    } else {
        PR_ERR("[WEATHER] fetch failed");
    }
}

static void __weather_timer_cb(TIMER_ID timer_id, void *arg)
{
    __weather_fetch();
}

/* NTP time sync → fetch weather immediately after network is ready */
static int __weather_time_sync_cb(void *data)
{
    __weather_fetch();
    return 0;
}

/**
 * @brief user defined log output api, in this demo, it will use uart0 as log-tx
 *
 * @param str log string
 * @return void
 */
void user_log_output_cb(const char *str)
{
    tal_uart_write(TUYA_UART_NUM_0, (const uint8_t *)str, strlen(str));
}

/**
 * @brief user defined upgrade notify callback, it will notify device a OTA request received
 *
 * @param client device info
 * @param upgrade the upgrade request info
 * @return void
 */
void user_upgrade_notify_on(tuya_iot_client_t *client, cJSON *upgrade)
{
    PR_INFO("----- Upgrade information -----");
    if (!upgrade) {
        PR_WARN("upgrade JSON is NULL");
        return;
    }

    cJSON *type_item    = cJSON_GetObjectItem(upgrade, "type");
    cJSON *version_item = cJSON_GetObjectItem(upgrade, "version");
    cJSON *size_item    = cJSON_GetObjectItem(upgrade, "size");
    cJSON *md5_item     = cJSON_GetObjectItem(upgrade, "md5");
    cJSON *hmac_item    = cJSON_GetObjectItem(upgrade, "hmac");
    cJSON *url_item     = cJSON_GetObjectItem(upgrade, "url");
    cJSON *https_item   = cJSON_GetObjectItem(upgrade, "httpsUrl");

    PR_INFO("OTA Channel: %d", cJSON_IsNumber(type_item) ? type_item->valueint : -1);
    PR_INFO("Version: %s", cJSON_IsString(version_item) ? version_item->valuestring : "N/A");
    PR_INFO("Size: %s", cJSON_IsString(size_item) ? size_item->valuestring : "N/A");
    PR_INFO("MD5: %s", cJSON_IsString(md5_item) ? md5_item->valuestring : "N/A");
    PR_INFO("HMAC: %s", cJSON_IsString(hmac_item) ? hmac_item->valuestring : "N/A");
    PR_INFO("URL: %s", cJSON_IsString(url_item) ? url_item->valuestring : "N/A");
    PR_INFO("HTTPS URL: %s", cJSON_IsString(https_item) ? https_item->valuestring : "N/A");
}

OPERATE_RET audio_dp_obj_proc(dp_obj_recv_t *dpobj)
{
    uint32_t index = 0;
    for (index = 0; index < dpobj->dpscnt; index++) {
        dp_obj_t *dp = dpobj->dps + index;
        PR_DEBUG("idx:%d dpid:%d type:%d ts:%u", index, dp->id, dp->type, dp->time_stamp);

        switch (dp->id) {
        case DPID_VOLUME: {
            uint8_t volume = dp->value.dp_value;
            PR_DEBUG("volume:%d", volume);
            ai_chat_set_volume(volume);
#if !defined(ENABLE_COMP_AI_DISPLAY) \
    && (!defined(ENABLE_CHAT_DISPLAY2) || (ENABLE_CHAT_DISPLAY2 != 1))
            app_display_show_volume(volume);
#endif
            break;
        }
        default:
            break;
        }
    }

    return OPRT_OK;
}

OPERATE_RET ai_audio_volume_upload(void)
{
    tuya_iot_client_t *client = tuya_iot_client_get();
    dp_obj_t           dp_obj = {0};

    uint8_t volume = ai_chat_get_volume();

    dp_obj.id             = DPID_VOLUME;
    dp_obj.type           = PROP_VALUE;
    dp_obj.value.dp_value = volume;

    PR_DEBUG("DP upload volume:%d", volume);

    return tuya_iot_dp_obj_report(client, client->activate.devid, &dp_obj, 1, 0);
}

/**
 * @brief user defined event handler
 *
 * @param client device info
 * @param event the event info
 * @return void
 */
void user_event_handler_on(tuya_iot_client_t *client, tuya_event_msg_t *event)
{
    PR_DEBUG("Tuya Event ID:%d(%s)", event->id, EVENT_ID2STR(event->id));
    PR_INFO("Device Free heap %d", tal_system_get_free_heap_size());

    switch (event->id) {
    case TUYA_EVENT_BIND_START:
        PR_INFO("Device Bind Start!");

#if defined(ENABLE_COMP_AI_AUDIO) && (ENABLE_COMP_AI_AUDIO == 1)
        ai_audio_player_alert(AI_AUDIO_ALERT_NETWORK_CFG);
#endif

        break;

    /* Print the QRCode for Tuya APP bind */
    case TUYA_EVENT_DIRECT_MQTT_CONNECTED: {
#if defined(ENABLE_QRCODE) && (ENABLE_QRCODE == 1)
        char buffer[255];
        sprintf(buffer, "https://smartapp.tuya.com/s/p?p=%s&uuid=%s&v=2.0", TUYA_PRODUCT_ID, license.uuid);
        qrcode_string_output(buffer, user_log_output_cb, 0);
#endif
    } break;

    case TUYA_EVENT_BIND_TOKEN_ON:
        break;

    /* MQTT with tuya cloud is connected, device online */
    case TUYA_EVENT_MQTT_CONNECTED:
        PR_INFO("Device MQTT Connected!");

        static uint8_t first = 1;
        if (first) {
            first = 0;

#if !defined(ENABLE_COMP_AI_DISPLAY) \
    && (!defined(ENABLE_CHAT_DISPLAY2) || (ENABLE_CHAT_DISPLAY2 != 1))
            app_display_show_network(1, 0);
#endif
            ai_audio_volume_upload();
        }
        break;

    /* MQTT with tuya cloud is disconnected, device offline */
    case TUYA_EVENT_MQTT_DISCONNECT:
        PR_INFO("Device MQTT DisConnected!");
        break;

    /* RECV upgrade request */
    case TUYA_EVENT_UPGRADE_NOTIFY:
        user_upgrade_notify_on(client, event->value.asJSON);
        break;

    /* Sync time with tuya Cloud */
    case TUYA_EVENT_TIMESTAMP_SYNC:
        PR_INFO("Sync timestamp:%d", event->value.asInteger);
        tal_event_publish("app.time.sync", NULL);
        break;

    case TUYA_EVENT_RESET: {
        tuya_reset_type_t reset_type = (tuya_reset_type_t)event->value.asInteger;
        PR_INFO("Device Reset:%d", reset_type);

        // TUYA_RESET_TYPE_FACTORY, TUYA_RESET_TYPE_REMOTE_FACTORY, TUYA_RESET_TYPE_DATA_FACTORY
        // Need remove the device application data from the kv store
    } break;
    case TUYA_EVENT_RESET_COMPLETE: {
        PR_INFO("Device Reset Complete!");

        // Restart the device
        tal_system_reset();
    } break;

    /* RECV OBJ DP */
    case TUYA_EVENT_DP_RECEIVE_OBJ: {
        dp_obj_recv_t *dpobj = event->value.dpobj;
        PR_DEBUG("SOC Rev DP Cmd t1:%d t2:%d CNT:%u", dpobj->cmd_tp, dpobj->dtt_tp, dpobj->dpscnt);
        if (dpobj->devid != NULL) {
            PR_DEBUG("devid.%s", dpobj->devid);
        }

        audio_dp_obj_proc(dpobj);

        tuya_iot_dp_obj_report(client, dpobj->devid, dpobj->dps, dpobj->dpscnt, 0);

    } break;

    /* RECV RAW DP */
    case TUYA_EVENT_DP_RECEIVE_RAW: {
        dp_raw_recv_t *dpraw = event->value.dpraw;
        PR_DEBUG("SOC Rev DP Cmd t1:%d t2:%d", dpraw->cmd_tp, dpraw->dtt_tp);
        if (dpraw->devid != NULL) {
            PR_DEBUG("devid.%s", dpraw->devid);
        }

        uint32_t  index = 0;
        dp_raw_t *dp    = &dpraw->dp;
        PR_DEBUG("dpid:%d type:RAW len:%d data:", dp->id, dp->len);
        for (index = 0; index < dp->len; index++) {
            PR_DEBUG_RAW("%02x", dp->data[index]);
        }

        tuya_iot_dp_raw_report(client, dpraw->devid, &dpraw->dp, 3);

    } break;

    default:
        break;
    }
}

/**
 * @brief user defined network check callback, it will check the network every 1sec,
 *        in this demo it alwasy return ture due to it's a wired demo
 *
 * @return true
 * @return false
 */
bool user_network_check(void)
{
    netmgr_status_e status = NETMGR_LINK_DOWN;
    netmgr_conn_get(NETCONN_AUTO, NETCONN_CMD_STATUS, &status);
    return status == NETMGR_LINK_DOWN ? false : true;
}

void user_main(void)
{
    int ret = OPRT_OK;

    //! open iot development kit runtim init
#if defined(ENABLE_EXT_RAM) && (ENABLE_EXT_RAM == 1)
    cJSON_InitHooks(&(cJSON_Hooks){.malloc_fn = tal_psram_malloc, .free_fn = tal_psram_free});
#else
    cJSON_InitHooks(&(cJSON_Hooks){.malloc_fn = tal_malloc, .free_fn = tal_free});
#endif

    tal_log_init(TAL_LOG_LEVEL_DEBUG, 1024, (TAL_LOG_OUTPUT_CB)tkl_log_output);

    PR_NOTICE("Application information:");
    PR_NOTICE("Project name:        %s", PROJECT_NAME);
    PR_NOTICE("App version:         %s", PROJECT_VERSION);
    PR_NOTICE("Compile time:        %s", __DATE__);
    PR_NOTICE("TuyaOpen version:    %s", OPEN_VERSION);
    PR_NOTICE("TuyaOpen commit-id:  %s", OPEN_COMMIT);
    PR_NOTICE("Platform chip:       %s", PLATFORM_CHIP);
    PR_NOTICE("Platform board:      %s", PLATFORM_BOARD);
    PR_NOTICE("Platform commit-id:  %s", PLATFORM_COMMIT);

    tal_kv_init(&(tal_kv_cfg_t){
        .seed = "vmlkasdh93dlvlcy",
        .key  = "dflfuap134ddlduq",
    });
    tal_sw_timer_init();
    tal_workq_init();
    tal_time_service_init();
    tal_cli_init();
    tuya_authorize_init();

    reset_netconfig_start();

    if (OPRT_OK != tuya_authorize_read(&license)) {
        license.uuid    = TUYA_OPENSDK_UUID;
        license.authkey = TUYA_OPENSDK_AUTHKEY;
        PR_WARN("Replace the TUYA_OPENSDK_UUID and TUYA_OPENSDK_AUTHKEY contents, otherwise the demo cannot work.\n \
                Visit https://platform.tuya.com/purchase/index?type=6 to get the open-sdk uuid and authkey.");
    }

    /* Initialize Tuya device configuration */
    ret = tuya_iot_init(&ai_client, &(const tuya_iot_config_t){
                                        .software_ver = PROJECT_VERSION,
                                        .productkey   = TUYA_PRODUCT_ID,
                                        .uuid         = license.uuid,
                                        .authkey      = license.authkey,
                                        // .firmware_key      = TUYA_DEVICE_FIRMWAREKEY,
                                        .event_handler = user_event_handler_on,
                                        .network_check = user_network_check,
                                    });
    assert(ret == OPRT_OK);

#if defined(ENABLE_LIBLWIP) && (ENABLE_LIBLWIP == 1)
    TUYA_LwIP_Init();
#endif

    // network init
    netmgr_type_e type = 0;
#if defined(ENABLE_WIFI) && (ENABLE_WIFI == 1)
    type |= NETCONN_WIFI;
#endif
#if defined(ENABLE_WIRED) && (ENABLE_WIRED == 1)
    type |= NETCONN_WIRED;
#endif
    netmgr_init(type);
#if defined(ENABLE_WIFI) && (ENABLE_WIFI == 1)
    netmgr_conn_set(NETCONN_WIFI, NETCONN_CMD_NETCFG, &(netcfg_args_t){.type = NETCFG_TUYA_BLE | NETCFG_TUYA_WIFI_AP});
#endif

    PR_DEBUG("tuya_iot_init success");

    ret = board_register_hardware();
    if (ret != OPRT_OK) {
        PR_ERR("board_register_hardware failed");
    }

#if defined(ENABLE_CHAT_DISPLAY2) && (ENABLE_CHAT_DISPLAY2 == 1)
    /* WeChat UI via display2 — handles LVGL + boot animation + UI internally */
    ret = app_display_init();
    if (ret != OPRT_OK) {
        PR_ERR("app_display_init failed");
    } else {
        /* --- SHT31 sensor I2C init (SCL=GPIO20, SDA=GPIO21, I2C0) --- */
        /* Init AFTER display to avoid pin conflicts with LCD/JTAG on BK7258 */
        PR_NOTICE("Initializing SHT31 sensor on I2C%d (SCL=GPIO%d, SDA=GPIO%d)",
                  SHT31_I2C_PORT, SHT31_SCL_PIN, SHT31_SDA_PIN);

        tkl_io_pinmux_config(SHT31_SCL_PIN, TUYA_IIC0_SCL);
        tkl_io_pinmux_config(SHT31_SDA_PIN, TUYA_IIC0_SDA);

        TUYA_IIC_BASE_CFG_T sht31_i2c_cfg = {
            .role = TUYA_IIC_MODE_MASTER,
            .speed = TUYA_IIC_BUS_SPEED_100K,
            .addr_width = TUYA_IIC_ADDRESS_7BIT,
        };
        ret = tkl_i2c_init(SHT31_I2C_PORT, &sht31_i2c_cfg);
        if (OPRT_OK != ret) {
            PR_ERR("SHT31 I2C init fail, err<%d>!", ret);
        } else {
            /* Create and start timer now that display queue is ready */
            tal_sw_timer_create(__sht31_timer_cb, NULL, &sg_sht31_timer_id);
            PR_NOTICE("SHT31 I2C initialized on I2C%d (SCL=GPIO%d, SDA=GPIO%d)",
                      SHT31_I2C_PORT, SHT31_SCL_PIN, SHT31_SDA_PIN);

            if (sg_sht31_timer_id) {
                ret = tal_sw_timer_start(sg_sht31_timer_id, SHT31_READ_INTERVAL_MS, TAL_TIMER_CYCLE);
                if (OPRT_OK != ret) {
                    PR_ERR("SHT31 timer start fail, err<%d>!", ret);
                } else {
                    PR_NOTICE("SHT31 sensor timer started: interval=%dms", SHT31_READ_INTERVAL_MS);
                    /* Fire first reading immediately, subsequent every 30 min */
                    __sht31_timer_cb(NULL, NULL);
                }
            }
        }

        /* --- Weather data timer (30 min) + NTP sync trigger --- */
        PR_NOTICE("Initializing weather data fetch: interval=%dms", WEATHER_READ_INTERVAL_MS);
        tal_sw_timer_create(__weather_timer_cb, NULL, &sg_weather_timer_id);
        if (sg_weather_timer_id) {
            ret = tal_sw_timer_start(sg_weather_timer_id, WEATHER_READ_INTERVAL_MS, TAL_TIMER_CYCLE);
            if (OPRT_OK != ret) {
                PR_ERR("Weather timer start fail, err<%d>!", ret);
            } else {
                PR_NOTICE("Weather timer started");
            }
        }
        /* Also fetch when NTP time syncs (network just became ready) */
        tal_event_subscribe("app.time.sync", "weather", __weather_time_sync_cb, SUBSCRIBE_TYPE_NORMAL);
    }
#else
#if !defined(ENABLE_COMP_AI_DISPLAY)
    app_display_init();
#endif
#endif

    ret = app_chat_bot_init();
    if (ret != OPRT_OK) {
        PR_ERR("app_chat_bot_init failed");
    }

#if defined(ENABLE_MULTI_ROLE_WAKEUP) && (ENABLE_MULTI_ROLE_WAKEUP == 1)
    ret = role_wakeup_uart_init();
    if (ret != OPRT_OK) {
        PR_ERR("role_wakeup_uart_init failed: %d", ret);
    }
#endif

#if defined(ENABLE_DUCKYCLAW_AGENT) && (ENABLE_DUCKYCLAW_AGENT == 1)
    ret = app_im_init();
    if (ret != OPRT_OK) {
        PR_ERR("app_im_init failed");
    }
#endif

#if defined(ENABLE_CHAT_DISPLAY2) && (ENABLE_CHAT_DISPLAY2 == 1)
    /* display2 already handles everything in its own app_display_init() task */
#elif defined(ENABLE_COMP_AI_DISPLAY) && (ENABLE_COMP_AI_DISPLAY == 1)
#if !defined(ENABLE_AI_CHAT_CUSTOM_UI) || (ENABLE_AI_CHAT_CUSTOM_UI != 1)
    ret = ai_chat_ui_init();
    if (ret != OPRT_OK) {
        PR_ERR("ai_chat_ui_init failed");
    }
#endif

#if defined(ENABLE_AI_CHAT_CUSTOM_UI) && (ENABLE_AI_CHAT_CUSTOM_UI == 1)
    ret = app_clock_init();
    if (ret != OPRT_OK) {
        PR_ERR("app_clock_init failed");
    }
#endif
#endif

#if defined(ENABLE_BATTERY) && (ENABLE_BATTERY == 1)
    ret = app_battery_init();
    if (ret != OPRT_OK) {
        PR_ERR("app_battery_init failed");
    }
#endif

    /* Start tuya iot task */
    tuya_iot_start(&ai_client);

    tkl_wifi_set_lp_mode(0, 0);

    reset_netconfig_check();

#if FORCE_RESET_NETCFG
    uint8_t *reset_marker = NULL;
    size_t reset_marker_len = 0;

    if (tal_kv_get(FORCE_RESET_NETCFG_MARKER, &reset_marker,
                   &reset_marker_len) != OPRT_OK) {
        const uint8_t reset_done = 1;

        ret = tal_kv_set(FORCE_RESET_NETCFG_MARKER, &reset_done,
                         sizeof(reset_done));
        if (ret == OPRT_OK) {
            PR_NOTICE("FORCE NETCFG: marker saved, clearing activation data");
            tal_system_sleep(1000);
            tuya_iot_reset(&ai_client);
            /* The yield loop processes RESET_COMPLETE and reboots the board. */
        } else {
            PR_ERR("FORCE NETCFG: failed to save marker, ret=%d", ret);
        }
    } else {
        if (reset_marker != NULL) {
            tal_kv_free(reset_marker);
        }
        PR_NOTICE("FORCE NETCFG: one-shot reset already completed");
    }
#endif

    for (;;) {
        /* Loop to receive packets, and handles client keepalive */
        tuya_iot_yield(&ai_client);
    }
}

/**
 * @brief main
 *
 * @param argc
 * @param argv
 * @return void
 */
#if OPERATING_SYSTEM == SYSTEM_LINUX
void main(int argc, char *argv[])
{
    user_main();
}
#else

/* Tuya thread handle */
static THREAD_HANDLE ty_app_thread = NULL;

/**
 * @brief  task thread
 *
 * @param[in] arg:Parameters when creating a task
 * @return none
 */
static void tuya_app_thread(void *arg)
{
    user_main();

    tal_thread_delete(ty_app_thread);
    ty_app_thread = NULL;
}

void tuya_app_main(void)
{
    THREAD_CFG_T thrd_param = {0};
    thrd_param.stackDepth   = 4096;
    thrd_param.priority     = 4;
    thrd_param.thrdname     = "tuya_app_main";
    tal_thread_create_and_start(&ty_app_thread, NULL, NULL, tuya_app_thread, NULL, &thrd_param);
}
#endif
