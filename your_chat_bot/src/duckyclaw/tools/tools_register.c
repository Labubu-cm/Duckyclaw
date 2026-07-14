/**
 * @file tools_register.c
 * @brief Trimmed MCP tool registration for your_chat_bot DuckyClaw agent
 * @version 0.1
 * @copyright Copyright (c) 2021-2026 Tuya Inc. All Rights Reserved.
 */

#include "tools_register.h"
#include "tool_files.h"
#include "tool_cron.h"
#include "tool_smart_home.h"
#include "tool_sensor.h"
#include "tool_weather.h"
#include "cron_service.h"
#include "memory_manager.h"
#include "skill_loader.h"
#include "duckyclaw_seed.h"

#include "ai_mcp_server.h"
#include "tal_api.h"

static OPERATE_RET __ai_mcp_init(void *data)
{
    (void)data;
    OPERATE_RET rt = OPRT_OK;

    TUYA_CALL_ERR_RETURN(ai_mcp_server_init("DuckyHome MCP Server", "1.0"));

    TUYA_CALL_ERR_LOG(tool_files_fs_init());
    TUYA_CALL_ERR_LOG(duckyclaw_seed_defaults());
    TUYA_CALL_ERR_LOG(cron_service_init());
    TUYA_CALL_ERR_LOG(cron_service_start());
    TUYA_CALL_ERR_LOG(memory_manager_init());
    TUYA_CALL_ERR_LOG(skill_loader_init());

    TUYA_CALL_ERR_LOG(tool_files_register());
    TUYA_CALL_ERR_LOG(tool_cron_register());
    TUYA_CALL_ERR_LOG(tool_smart_home_register());
    TUYA_CALL_ERR_LOG(tool_sensor_register());
    TUYA_CALL_ERR_LOG(tool_weather_register());

    PR_INFO("DuckyHome MCP tools registered (files, cron, smart_home, sensor, weather)");
    return rt;
}

OPERATE_RET tool_registry_init(void)
{
    tal_event_subscribe(EVENT_MQTT_CONNECTED, "duckyclaw_mcp_init",
                        __ai_mcp_init, SUBSCRIBE_TYPE_ONETIME);
    PR_DEBUG("DuckyClaw tool registry subscribed");
    return OPRT_OK;
}
