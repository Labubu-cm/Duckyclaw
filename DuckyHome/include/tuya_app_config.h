/**
 * @file tuya_app_config.h
 * @brief DuckyClaw / IM configuration for your_chat_bot
 * @version 0.1
 * @copyright Copyright (c) 2021-2026 Tuya Inc. All Rights Reserved.
 */

#ifndef __TUYA_APP_CONFIG_H__
#define __TUYA_APP_CONFIG_H__

#include "tuya_cloud_types.h"

#if __has_include("tuya_app_config_secrets.h")
#include "tuya_app_config_secrets.h"
#endif

#ifdef __cplusplus
extern "C" {
#endif

#ifndef IM_SECRET_CHANNEL_MODE
#define IM_SECRET_CHANNEL_MODE      "feishu"
#endif

#ifndef IM_SECRET_FS_APP_ID
#define IM_SECRET_FS_APP_ID         ""
#endif

#ifndef IM_SECRET_FS_APP_SECRET
#define IM_SECRET_FS_APP_SECRET     ""
#endif

#ifndef IM_SECRET_TG_TOKEN
#define IM_SECRET_TG_TOKEN          ""
#endif

#ifndef IM_SECRET_DC_TOKEN
#define IM_SECRET_DC_TOKEN          ""
#endif

#ifndef IM_SECRET_DC_CHANNEL_ID
#define IM_SECRET_DC_CHANNEL_ID     ""
#endif

#ifndef IM_SECRET_QQ_APP_ID
#define IM_SECRET_QQ_APP_ID         ""
#endif

#ifndef IM_SECRET_QQ_CLIENT_SECRET
#define IM_SECRET_QQ_CLIENT_SECRET  ""
#endif

#ifndef CLAW_WS_AUTH_TOKEN
#define CLAW_WS_AUTH_TOKEN          ""
#endif

#ifndef OPENCLAW_GATEWAY_HOST
#define OPENCLAW_GATEWAY_HOST         "192.168.1.1"
#endif

#ifndef OPENCLAW_GATEWAY_PORT
#define OPENCLAW_GATEWAY_PORT         18789
#endif

#ifndef OPENCLAW_GATEWAY_TOKEN
#define OPENCLAW_GATEWAY_TOKEN        ""
#endif

#ifndef DUCKYCLAW_DEVICE_ID
#define DUCKYCLAW_DEVICE_ID           "duckyhome-001"
#endif

#ifdef __cplusplus
}
#endif

#endif /* __TUYA_APP_CONFIG_H__ */
