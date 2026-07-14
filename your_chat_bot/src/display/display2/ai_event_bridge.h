/**
 * @file ai_event_bridge.h
 * @brief Header for display2 AI event bridge
 */
#ifndef __AI_EVENT_BRIDGE_H__
#define __AI_EVENT_BRIDGE_H__

#include "ai_chat_main.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Custom AI event handler for display2 WeChat UI.
 *
 * Translates AI notification events (ASR, TTS, emotions, etc.) into
 * display2's app_display_send_msg() calls for the WeChat UI.
 *
 * @param event AI notification event from the SDK
 */
void ai_chat_ui_handle_event_display2(AI_NOTIFY_EVENT_T *event);

#ifdef __cplusplus
}
#endif

#endif /* __AI_EVENT_BRIDGE_H__ */
