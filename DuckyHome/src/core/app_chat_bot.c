/**
 * @file app_chat_bot.c
 * @brief app_chat_bot module is used to
 * @version 0.1
 * @date 2025-03-25
 */

#include "tal_api.h"

#include "netmgr.h"

#include "ai_chat_main.h"
#include "app_chat_bot.h"

#if defined(ENABLE_CHAT_DISPLAY2) && (ENABLE_CHAT_DISPLAY2 == 1)
#include "ai_event_bridge.h"
#include "app_display.h"
#else
#include "app_display_simple.h"
#endif

#if defined(ENABLE_COMP_AI_DISPLAY) && (ENABLE_COMP_AI_DISPLAY == 1)
#include "ai_ui_manage.h"
extern void ai_chat_ui_handle_event(AI_NOTIFY_EVENT_T *event);

#if defined(ENABLE_AI_CHAT_CUSTOM_UI) && (ENABLE_AI_CHAT_CUSTOM_UI == 1) && \
    (!defined(ENABLE_CHAT_DISPLAY2) || (ENABLE_CHAT_DISPLAY2 != 1))
#include "app_ui.h"
#endif
#endif

#if defined(ENABLE_WIFI) && (ENABLE_WIFI == 1)
#include "tkl_wifi.h"
#endif

#if defined(ENABLE_CHAT_DISPLAY2) && (ENABLE_CHAT_DISPLAY2 == 1) \
    && defined(ENABLE_BATTERY) && (ENABLE_BATTERY == 1)
#include "app_battery.h"
#endif

#if defined(ENABLE_GESTURE) && (ENABLE_GESTURE == 1)
#include "gesture.h"
#endif

#if defined(ENABLE_DUCKYCLAW_AGENT) && (ENABLE_DUCKYCLAW_AGENT == 1)
#include "sys_bus.h"
#include "voice_bridge.h"
#include "agent_loop.h"
#include "tools_register.h"
#include "duckyclaw_chat.h"
#endif
/***********************************************************
************************macro define************************
***********************************************************/
#define PRINTF_FREE_HEAP_TTIME (10 * 1000)
#define DISP_NET_STATUS_TIME   (1 * 1000)

/***********************************************************
***********************typedef define***********************
***********************************************************/

/***********************************************************
***********************const declaration********************
***********************************************************/

/***********************************************************
***********************variable define**********************
***********************************************************/
static TIMER_ID sg_printf_heap_tm;
static TIMER_ID sg_disp_status_tm;
/***********************************************************
***********************function define**********************
***********************************************************/
static void __printf_free_heap_tm_cb(TIMER_ID timer_id, void *arg)
{
#if defined(ENABLE_EXT_RAM) && (ENABLE_EXT_RAM == 1)
    uint32_t free_heap       = tal_system_get_free_heap_size();
    uint32_t free_psram_heap = tal_psram_get_free_heap_size();
    PR_INFO("Free heap size:%d, Free psram heap size:%d", free_heap, free_psram_heap);
#else
    uint32_t free_heap = tal_system_get_free_heap_size();
    PR_INFO("Free heap size:%d", free_heap);
#endif
}

static void __display_status_tm_cb(TIMER_ID timer_id, void *arg)
{
    netmgr_status_e net_status = NETMGR_LINK_DOWN;
    netmgr_conn_get(NETCONN_AUTO, NETCONN_CMD_STATUS, &net_status);

#if defined(ENABLE_COMP_AI_DISPLAY) && (ENABLE_COMP_AI_DISPLAY == 1)
    /* AI display: send WiFi status via ai_ui_disp_msg */
    {
        AI_UI_WIFI_STATUS_E wifi_status = AI_UI_WIFI_STATUS_DISCONNECTED;

        if (net_status == NETMGR_LINK_UP) {
#if defined(ENABLE_WIFI) && (ENABLE_WIFI == 1)
            int8_t rssi = 0;
            tkl_wifi_station_get_conn_ap_rssi(&rssi);
            if (rssi >= -60) {
                wifi_status = AI_UI_WIFI_STATUS_GOOD;
            } else if (rssi >= -70) {
                wifi_status = AI_UI_WIFI_STATUS_FAIR;
            } else {
                wifi_status = AI_UI_WIFI_STATUS_WEAK;
            }
#else
            wifi_status = AI_UI_WIFI_STATUS_GOOD;
#endif
        }
        ai_ui_disp_msg(AI_UI_DISP_NETWORK, (uint8_t *)&wifi_status, sizeof(AI_UI_WIFI_STATUS_E));
    }
#elif (!defined(ENABLE_CHAT_DISPLAY2) || (ENABLE_CHAT_DISPLAY2 != 1))
    /* Simple display or no display: use app_display_show_network */
    {
        if (net_status == NETMGR_LINK_UP) {
#if defined(ENABLE_WIFI) && (ENABLE_WIFI == 1)
            int8_t rssi = 0;
            tkl_wifi_station_get_conn_ap_rssi(&rssi);
            app_display_show_network(1, rssi);
#else
            app_display_show_network(1, 0);
#endif
        } else {
            app_display_show_network(0, 0);
        }
    }
#endif
/* Note: when ENABLE_CHAT_DISPLAY2 is active, network status is displayed
 * by the display2 UI (WiFi icon on home/settings screen), so no extra
 * action is needed here. */

#if defined(ENABLE_CHAT_DISPLAY2) && (ENABLE_CHAT_DISPLAY2 == 1) \
    && defined(ENABLE_BATTERY) && (ENABLE_BATTERY == 1)
    {
        uint8_t pct;
        bool charging;
        app_battery_get_status(&pct, &charging);
        if (pct <= 100) {
            char buf[24];
            snprintf(buf, sizeof(buf), "B:%d C:%d", pct, charging ? 1 : 0);
            app_display_send_msg(TY_DISPLAY_TP_BATTERY, (uint8_t *)buf, strlen(buf));
        }
    }
#endif
}

#if defined(ENABLE_COMP_AI_VIDEO) && (ENABLE_COMP_AI_VIDEO == 1)
static void __ai_video_display_flush(TDL_CAMERA_FRAME_T *frame)
{
    (void)frame;
}
#endif

#if defined(ENABLE_COMP_AI_PICTURE) && (ENABLE_COMP_AI_PICTURE == 1)
static void __ai_picture_output_notify_cb(AI_PICTURE_OUTPUT_NOTIFY_T *info)
{
    OPERATE_RET rt = OPRT_OK;

    if(NULL == info) {
        return;
    }

    if(AI_PICTURE_OUTPUT_START == info->event) {
        AI_PICTURE_CONVERT_CFG_T convert_cfg = {
            .in_fmt = TUYA_FRAME_FMT_JPEG,
            .in_frame_size = info->total_size,
            .out_fmt = TUYA_FRAME_FMT_RGB565,
        };

        TUYA_CALL_ERR_LOG(ai_picture_convert_start(&convert_cfg)); 
    }else if(AI_PICTURE_OUTPUT_SUCCESS == info->event) {
        AI_PICTURE_INFO_T picture_info;

        memset(&picture_info, 0, sizeof(AI_PICTURE_INFO_T));

        rt = ai_picture_convert(&picture_info);
        if(rt == OPRT_OK) {
            PR_NOTICE("Picture convert success: fmt=%d, width=%d, height=%d, size=%d",\
                       picture_info.fmt, picture_info.width, picture_info.height, picture_info.frame_size);
        }
    
        TUYA_CALL_ERR_LOG(ai_picture_convert_stop());
    }else if(AI_PICTURE_OUTPUT_FAILED == info->event) {
        TUYA_CALL_ERR_LOG(ai_picture_convert_stop());
    }else {
        ;
    }
}

void __ai_picture_output_cb(uint8_t *data, uint32_t len, bool is_eof)
{
    ai_picture_convert_feed(data, len);
}

#endif


#if !defined(ENABLE_COMP_AI_DISPLAY) \
    && (!defined(ENABLE_CHAT_DISPLAY2) || (ENABLE_CHAT_DISPLAY2 != 1))
static void __ai_chat_handle_event(AI_NOTIFY_EVENT_T *event)
{
    (void)event;
}
#endif

OPERATE_RET app_chat_bot_init(void)
{
    OPERATE_RET rt = OPRT_OK;

#if defined(ENABLE_CHAT_DISPLAY2) && (ENABLE_CHAT_DISPLAY2 == 1)
    /* display2 handles UI init via app_display_init() in its own task */
#elif defined(ENABLE_COMP_AI_DISPLAY) && (ENABLE_COMP_AI_DISPLAY == 1)
#if defined(ENABLE_AI_CHAT_CUSTOM_UI) && (ENABLE_AI_CHAT_CUSTOM_UI == 1)
    TUYA_CALL_ERR_RETURN(app_ai_ui_register());
#endif
#endif

#if defined(ENABLE_DUCKYCLAW_AGENT) && (ENABLE_DUCKYCLAW_AGENT == 1)
    TUYA_CALL_ERR_RETURN(sys_bus_init());
    TUYA_CALL_ERR_RETURN(voice_bridge_init());
    TUYA_CALL_ERR_RETURN(duckyclaw_chat_init());
#else
    AI_CHAT_MODE_CFG_T ai_chat_cfg = {
        .default_mode = AI_CHAT_MODE_WAKEUP,
        .default_vol  = 70,
#if defined(ENABLE_CHAT_DISPLAY2) && (ENABLE_CHAT_DISPLAY2 == 1)
        .evt_cb       = ai_chat_ui_handle_event_display2,
#elif defined(ENABLE_COMP_AI_DISPLAY) && (ENABLE_COMP_AI_DISPLAY == 1)
        .evt_cb       = ai_chat_ui_handle_event,
#else
        .evt_cb       = __ai_chat_handle_event,
#endif
    };
    TUYA_CALL_ERR_RETURN(ai_chat_init(&ai_chat_cfg));
#endif

#if defined(ENABLE_COMP_AI_VIDEO) && (ENABLE_COMP_AI_VIDEO == 1)
    AI_VIDEO_CFG_T ai_video_cfg = {
        .disp_flush_cb = __ai_video_display_flush,
    };

    TUYA_CALL_ERR_LOG(ai_video_init(&ai_video_cfg));
#endif

#if defined(ENABLE_COMP_AI_MCP) && (ENABLE_COMP_AI_MCP == 1)
#if !defined(ENABLE_DUCKYCLAW_AGENT) || (ENABLE_DUCKYCLAW_AGENT == 0)
    TUYA_CALL_ERR_RETURN(ai_mcp_init());
#else
    TUYA_CALL_ERR_RETURN(tool_registry_init());
    TUYA_CALL_ERR_RETURN(agent_loop_init());
#endif
#endif

#if defined(ENABLE_COMP_AI_PICTURE) && (ENABLE_COMP_AI_PICTURE == 1)
    AI_PICTURE_OUTPUT_CFG_T picture_output_cfg = {
        .notify_cb = __ai_picture_output_notify_cb,
        .output_cb = __ai_picture_output_cb,
    };

    TUYA_CALL_ERR_RETURN(ai_picture_output_init(&picture_output_cfg));
#endif

    // Free heap size
    tal_sw_timer_create(__printf_free_heap_tm_cb, NULL, &sg_printf_heap_tm);
    tal_sw_timer_start(sg_printf_heap_tm, PRINTF_FREE_HEAP_TTIME, TAL_TIMER_CYCLE);

    // display status update
    tal_sw_timer_create(__display_status_tm_cb, NULL, &sg_disp_status_tm);
    tal_sw_timer_start(sg_disp_status_tm, DISP_NET_STATUS_TIME, TAL_TIMER_CYCLE);

#if defined(ENABLE_GESTURE) && (ENABLE_GESTURE == 1)
    {
        OPERATE_RET __ret = gesture_init();
        if (__ret != OPRT_OK) {
            PR_ERR("gesture_init failed: %d", __ret);
        }
    }
#endif

    return OPRT_OK;
}
