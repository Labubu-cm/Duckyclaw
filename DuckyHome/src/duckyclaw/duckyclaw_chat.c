/**
 * @file duckyclaw_chat.c
 * @brief AI event handler bridging cloud AI to agent loop, TTS, display2, and IM
 * @version 0.1
 * @copyright Copyright (c) 2021-2026 Tuya Inc. All Rights Reserved.
 */

#include "duckyclaw_chat.h"
#include "duckyclaw_config.h"
#include "voice_bridge.h"
#include "agent_loop.h"
#include "app_im.h"
#include "sys_bus.h"
#include "im_config.h"

#include "tal_api.h"
#include "ai_agent.h"
#include "ai_mcp_server.h"

#include <string.h>

#if defined(ENABLE_CHAT_DISPLAY2) && (ENABLE_CHAT_DISPLAY2 == 1)
#include "ai_event_bridge.h"
#include "app_display.h"
#endif

static char    *s_stream_data       = NULL;
static uint32_t s_stream_write_offs = 0;
static bool     s_stream_active     = false;
static bool     s_turn_end_notified = false;

void duckyclaw_chat_prepare_response(void)
{
    if (s_stream_data) {
        memset(s_stream_data, 0, STREAM_DATA_MAX_LEN);
    }
    s_stream_write_offs = 0;
    s_stream_active = false;
    s_turn_end_notified = false;
}

void duckyclaw_chat_send_response(const char *text)
{
    if (!text || text[0] == '\0') {
        return;
    }

    PR_DEBUG("duckyclaw voice response: %.80s", text);

#if defined(ENABLE_CHAT_DISPLAY2) && (ENABLE_CHAT_DISPLAY2 == 1)
    app_display_send_msg(TY_DISPLAY_TP_ASSISTANT_MSG,
                         (uint8_t *)text, (int)strlen(text));
#endif

    ai_agent_send_text((char *)text);
}

OPERATE_RET duckyclaw_route_response(const char *channel, const char *chat_id,
                                     const char *text)
{
    if (!text || text[0] == '\0') {
        return OPRT_INVALID_PARM;
    }

    if (channel && strcmp(channel, SYS_CHAN_VOICE) == 0) {
        duckyclaw_chat_send_response(text);
        return OPRT_OK;
    }

    if (channel && strcmp(channel, SYS_CHAN_CRON) == 0) {
        const char *im_ch  = app_im_get_channel();
        const char *im_cid = app_im_get_chat_id();
        if (im_ch && im_ch[0] && im_cid && im_cid[0] &&
            strcmp(im_ch, SYS_CHAN_VOICE) != 0 &&
            strcmp(im_ch, IM_CHAN_OFF) != 0) {
            app_im_set_target(im_ch, im_cid);
            return app_im_bot_send_message(text);
        }
        PR_INFO("cron reminder (no IM target): %.120s", text);
        return OPRT_OK;
    }

    if (channel && chat_id) {
        app_im_set_target(channel, chat_id);
    }

    return app_im_bot_send_message(text);
}

static void __duckyclaw_chat_event_cb(AI_NOTIFY_EVENT_T *event)
{
    if (!event) {
        return;
    }

    bool forward_to_ui = true;

    switch (event->type) {
    case AI_USER_EVT_ASR_OK: {
        AI_NOTIFY_TEXT_T *asr = (AI_NOTIFY_TEXT_T *)event->data;
        if (asr && asr->datalen > 0 && asr->data) {
            agent_loop_cancel_current_turn();
            if (s_stream_data) {
                memset(s_stream_data, 0, STREAM_DATA_MAX_LEN);
            }
            s_stream_write_offs = 0;
            s_stream_active = false;
            s_turn_end_notified = false;
            char *text = (char *)claw_malloc(asr->datalen + 1);
            if (text) {
                memcpy(text, asr->data, asr->datalen);
                text[asr->datalen] = '\0';
                voice_bridge_push_asr(text);
                claw_free(text);
            }
        }
    } break;

    case AI_USER_EVT_TEXT_STREAM_START: {
        if (agent_loop_turn_cancelled()) {
            forward_to_ui = false;
            break;
        }
        if (!s_stream_data) {
            s_stream_data = (char *)claw_malloc(STREAM_DATA_MAX_LEN);
            if (!s_stream_data) {
                PR_ERR("duckyclaw_chat: stream buffer alloc failed");
                return;
            }
        }
        memset(s_stream_data, 0, STREAM_DATA_MAX_LEN);
        s_stream_write_offs = 0;
        s_stream_active = true;

        AI_NOTIFY_TEXT_T *text = (AI_NOTIFY_TEXT_T *)event->data;
        if (text && text->datalen > 0 && text->data) {
            size_t to_copy = text->datalen;
            if (s_stream_write_offs + to_copy > STREAM_DATA_MAX_LEN) {
                to_copy = STREAM_DATA_MAX_LEN - s_stream_write_offs;
            }
            memcpy(s_stream_data + s_stream_write_offs, text->data, to_copy);
            s_stream_write_offs += to_copy;
        }
    } break;

    case AI_USER_EVT_TEXT_STREAM_DATA: {
        if (!s_stream_data || agent_loop_turn_cancelled()) {
            forward_to_ui = false;
            break;
        }

        /* A response after interruption can resume with DATA instead of START. */
        if (!s_stream_active) {
            memset(s_stream_data, 0, STREAM_DATA_MAX_LEN);
            s_stream_write_offs = 0;
            s_stream_active = true;
        }

        AI_NOTIFY_TEXT_T *text = (AI_NOTIFY_TEXT_T *)event->data;
        if (!text || text->datalen == 0 || !text->data) {
            break;
        }

        if (s_stream_write_offs + text->datalen >= STREAM_DATA_MAX_LEN) {
            if (!agent_loop_in_tool_loop()) {
                const char *ch = app_im_get_channel();
                const char *cid = app_im_get_chat_id();
                if (ch && strcmp(ch, SYS_CHAN_VOICE) != 0) {
                    duckyclaw_route_response(ch, cid, s_stream_data);
                }
            }
            memset(s_stream_data, 0, STREAM_DATA_MAX_LEN);
            s_stream_write_offs = 0;
        }

        if (s_stream_write_offs + text->datalen < STREAM_DATA_MAX_LEN) {
            memcpy(s_stream_data + s_stream_write_offs, text->data, text->datalen);
            s_stream_write_offs += text->datalen;
        }
    } break;

    case AI_USER_EVT_TEXT_STREAM_STOP: {
        if (agent_loop_turn_cancelled()) {
            forward_to_ui = false;
            break;
        }
        AI_NOTIFY_TEXT_T *text = (AI_NOTIFY_TEXT_T *)event->data;
        if (s_stream_data && text && text->datalen > 0 && text->data &&
            s_stream_write_offs + text->datalen < STREAM_DATA_MAX_LEN) {
            memcpy(s_stream_data + s_stream_write_offs, text->data, text->datalen);
            s_stream_write_offs += text->datalen;
        }
        if (s_stream_data && s_stream_write_offs > 0) {
            s_stream_data[s_stream_write_offs] = '\0';
            build_current_context("assistant", s_stream_data);
        }
        s_stream_active = false;
    } break;

    case AI_USER_EVT_END: {
        if (agent_loop_turn_cancelled()) {
            if (s_stream_data) {
                memset(s_stream_data, 0, STREAM_DATA_MAX_LEN);
            }
            s_stream_write_offs = 0;
            s_stream_active = false;
            forward_to_ui = false;
            break;
        }
        if (s_turn_end_notified) {
            PR_WARN("Duplicate AI turn END ignored");
            forward_to_ui = false;
            break;
        }
        s_turn_end_notified = true;
        if (s_stream_data) {
            agent_loop_set_last_response(s_stream_data);
        }
        agent_loop_notify_turn_done();

        if (s_stream_data) {
            memset(s_stream_data, 0, STREAM_DATA_MAX_LEN);
        }
        s_stream_write_offs = 0;
        s_stream_active = false;
    } break;

    case AI_USER_EVT_TEXT_STREAM_ABORT: {
        agent_loop_cancel_current_turn();
        if (s_stream_data) {
            memset(s_stream_data, 0, STREAM_DATA_MAX_LEN);
        }
        s_stream_write_offs = 0;
        s_stream_active = false;
        s_turn_end_notified = true;
    } break;

    default:
        break;
    }

#if defined(ENABLE_CHAT_DISPLAY2) && (ENABLE_CHAT_DISPLAY2 == 1)
    /* Cancelled and duplicate callbacks must not leak stale text into the UI. */
    if (forward_to_ui) {
        ai_chat_ui_handle_event_display2(event);
    }
#endif
}

OPERATE_RET duckyclaw_chat_init(void)
{
    OPERATE_RET rt;

    AI_CHAT_MODE_CFG_T ai_chat_cfg = {
        .default_mode = AI_CHAT_MODE_WAKEUP,
        .default_vol  = 70,
        .evt_cb       = __duckyclaw_chat_event_cb,
    };

    TUYA_CALL_ERR_RETURN(ai_chat_init(&ai_chat_cfg));
    PR_INFO("DuckyClaw chat layer initialized");
    return OPRT_OK;
}

const char *duckyclaw_chat_get_stream(void)
{
    return s_stream_data;
}
