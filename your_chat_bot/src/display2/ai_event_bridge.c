/**
 * @file ai_event_bridge.c
 * @brief Bridge AI chat events to display2 WeChat UI message queue
 *
 * Provides a custom event handler that translates the SDK's AI notification
 * events into display2's app_display_send_msg() calls for the WeChat UI.
 */
#include "tuya_cloud_types.h"

#if defined(ENABLE_CHAT_DISPLAY2) && (ENABLE_CHAT_DISPLAY2 == 1)

#include "tal_api.h"
#include "ai_ui_manage.h"
#include "ai_chat_main.h"
#include "app_display.h"
#include "lang_config.h"
#include "skill_emotion.h"
#include "ai_event_bridge.h"

#include <string.h>

/***********************************************************
***********************function define**********************
***********************************************************/

static void __bridge_send_system_msg(const char *msg)
{
    app_display_send_msg(TY_DISPLAY_TP_SYSTEM_MSG, (uint8_t *)msg,
                         msg ? strlen(msg) : 0);
}

static void __bridge_disp_mode_state(AI_MODE_STATE_E state)
{
    switch (state) {
    case AI_MODE_STATE_INIT:
        app_display_send_msg(TY_DISPLAY_TP_EMOTION,
                             (uint8_t *)EMOJI_NEUTRAL, strlen(EMOJI_NEUTRAL));
        app_display_send_msg(TY_DISPLAY_TP_STATUS,
                             (uint8_t *)PROVISIONING, strlen(PROVISIONING));
        break;
    case AI_MODE_STATE_IDLE:
        app_display_send_msg(TY_DISPLAY_TP_EMOTION,
                             (uint8_t *)EMOJI_NEUTRAL, strlen(EMOJI_NEUTRAL));
        app_display_send_msg(TY_DISPLAY_TP_STATUS,
                             (uint8_t *)STANDBY, strlen(STANDBY));
        break;
    case AI_MODE_STATE_LISTEN:
        app_display_send_msg(TY_DISPLAY_TP_STATUS,
                             (uint8_t *)LISTENING, strlen(LISTENING));
        break;
    case AI_MODE_STATE_SPEAK:
        app_display_send_msg(TY_DISPLAY_TP_STATUS,
                             (uint8_t *)SPEAKING, strlen(SPEAKING));
        break;
    case AI_MODE_STATE_UPLOAD:
        app_display_send_msg(TY_DISPLAY_TP_STATUS,
                             (uint8_t *)UPLOADING, strlen(UPLOADING));
        break;
    default:
        break;
    }
}

void ai_chat_ui_handle_event_display2(AI_NOTIFY_EVENT_T *event)
{
    AI_NOTIFY_TEXT_T *text = NULL;

    if (NULL == event) {
        return;
    }

    switch (event->type) {
    case AI_USER_EVT_ASR_OK: {
        text = (AI_NOTIFY_TEXT_T *)event->data;
        if (text && text->datalen > 0 && text->data) {
            app_display_send_msg(TY_DISPLAY_TP_USER_MSG,
                                 (uint8_t *)text->data, text->datalen);
        }
    } break;

    case AI_USER_EVT_TEXT_STREAM_START:
    case AI_USER_EVT_TEXT_STREAM_DATA:
    case AI_USER_EVT_TEXT_STREAM_STOP: {
        text = (AI_NOTIFY_TEXT_T *)event->data;
        if (text && text->datalen > 0 && text->data) {
            app_display_send_msg(TY_DISPLAY_TP_ASSISTANT_MSG,
                                 (uint8_t *)text->data, text->datalen);
        }
    } break;

    case AI_USER_EVT_CHAT_BREAK: {
        __bridge_send_system_msg("对话中断");
    } break;

    case AI_USER_EVT_LLM_EMOTION:
    case AI_USER_EVT_EMOTION: {
        AI_NOTIFY_EMO_T *emo = (AI_NOTIFY_EMO_T *)(event->data);
        if (emo) {
            PR_NOTICE("emoji: %s, name: %s", emo->emoji, emo->name);
            app_display_send_msg(TY_DISPLAY_TP_EMOTION,
                                 (uint8_t *)emo->name, strlen(emo->name));
        }
    } break;

    case AI_USER_EVT_MODE_STATE_UPDATE: {
        AI_MODE_STATE_E state = (AI_MODE_STATE_E)(event->data);
        __bridge_disp_mode_state(state);
    } break;

    case AI_USER_EVT_MODE_SWITCH: {
        AI_CHAT_MODE_E mode = (AI_CHAT_MODE_E)(event->data);
        char          *name = ai_get_mode_name_str(mode);
        if (name) {
            __bridge_send_system_msg(name);
        }
    } break;

    default:
        break;
    }
}

#endif /* ENABLE_CHAT_DISPLAY2 */
