/**
 * @file duckyclaw_chat.h
 * @brief DuckyClaw chat integration for your_chat_bot (display2 + TTS + IM routing)
 * @version 0.1
 * @copyright Copyright (c) 2021-2026 Tuya Inc. All Rights Reserved.
 */

#ifndef DUCKYCLAW_CHAT_H
#define DUCKYCLAW_CHAT_H

#include "tuya_cloud_types.h"
#include "ai_chat_main.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize DuckyClaw chat layer (replaces ai_chat_init when agent enabled)
 * @return OPRT_OK on success
 */
OPERATE_RET duckyclaw_chat_init(void);

/**
 * @brief Reset per-request stream state before sending a new AI request.
 */
void duckyclaw_chat_prepare_response(void);

/**
 * @brief Send response via TTS and display2 LCD (voice channel)
 * @param[in] text Response text
 */
void duckyclaw_chat_send_response(const char *text);

/**
 * @brief Route agent response to voice (TTS+LCD) or IM channel
 * @param[in] channel Source channel name
 * @param[in] chat_id Target chat id
 * @param[in] text Response text
 * @return OPRT_OK on success
 */
OPERATE_RET duckyclaw_route_response(const char *channel, const char *chat_id,
                                     const char *text);

/**
 * @brief Get pointer to current AI text stream buffer (may be NULL if no stream active)
 * @return const char pointer to stream data, or NULL
 */
const char *duckyclaw_chat_get_stream(void);

#ifdef __cplusplus
}
#endif

#endif /* DUCKYCLAW_CHAT_H */
