/**
 * @file voice_bridge.h
 * @brief Bridges ASR text into DuckyClaw sys_bus for agent loop processing
 * @version 0.1
 * @copyright Copyright (c) 2021-2026 Tuya Inc. All Rights Reserved.
 */

#ifndef VOICE_BRIDGE_H
#define VOICE_BRIDGE_H

#include "tuya_cloud_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize the voice bridge
 * @return OPRT_OK on success
 */
OPERATE_RET voice_bridge_init(void);

/**
 * @brief Push ASR-recognized text into the agent inbound queue
 * @param[in] asr_text Null-terminated ASR text (internal copy made)
 * @return OPRT_OK on success
 */
OPERATE_RET voice_bridge_push_asr(const char *asr_text);

#ifdef __cplusplus
}
#endif

#endif /* VOICE_BRIDGE_H */
