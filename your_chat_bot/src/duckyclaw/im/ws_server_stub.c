/**
 * @file ws_server_stub.c
 * @brief WebSocket server stubs for your_chat_bot (Feishu-only IM path)
 * @version 0.1
 * @copyright Copyright (c) 2021-2026 Tuya Inc. All Rights Reserved.
 */

#include "ws_server.h"
#include "tuya_error_code.h"

OPERATE_RET ws_server_start(void)
{
    return OPRT_OK;
}

OPERATE_RET ws_server_send(const char *chat_id, const char *text)
{
    (void)chat_id;
    (void)text;
    return OPRT_NOT_FOUND;
}

OPERATE_RET ws_server_stop(void)
{
    return OPRT_OK;
}

OPERATE_RET ws_server_set_token(const char *token)
{
    (void)token;
    return OPRT_OK;
}
