/**
 * @file voice_bridge.c
 * @brief ASR → sys_bus → agent loop bridge
 * @version 0.1
 * @copyright Copyright (c) 2021-2026 Tuya Inc. All Rights Reserved.
 */

#include "voice_bridge.h"
#include "duckyclaw_config.h"
#include "sys_bus.h"

#include "tal_api.h"
#include <string.h>

OPERATE_RET voice_bridge_init(void)
{
    PR_INFO("Voice bridge initialized");
    return OPRT_OK;
}

OPERATE_RET voice_bridge_push_asr(const char *asr_text)
{
    if (!asr_text || asr_text[0] == '\0') {
        return OPRT_INVALID_PARM;
    }

    size_t len = strlen(asr_text);
    char *copy = (char *)claw_malloc(len + 1);
    if (!copy) {
        PR_ERR("voice_bridge: malloc(%u) failed", (unsigned)(len + 1));
        return OPRT_MALLOC_FAILED;
    }
    memcpy(copy, asr_text, len + 1);

    sys_msg_t msg = {0};
    strncpy(msg.channel, SYS_CHAN_VOICE, sizeof(msg.channel) - 1);
    strncpy(msg.chat_id, "local", sizeof(msg.chat_id) - 1);
    msg.content = copy;

    OPERATE_RET rt = sys_bus_push_inbound(&msg);
    if (rt != OPRT_OK) {
        PR_ERR("voice_bridge: sys_bus_push_inbound failed (rt=%d)", rt);
        claw_free(copy);
        return rt;
    }

    PR_DEBUG("voice_bridge: pushed ASR text (len=%u)", (unsigned)len);
    return OPRT_OK;
}
