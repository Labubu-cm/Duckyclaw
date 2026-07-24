/**
 * @file agent_loop.h
 * @brief Agent loop public interface
 * @version 0.4
 * @copyright Copyright (c) 2021-2026 Tuya Inc. All Rights Reserved.
 */

#ifndef __AGENT_LOOP_H__
#define __AGENT_LOOP_H__

#include "tuya_cloud_types.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

OPERATE_RET agent_loop_init(void);
OPERATE_RET build_current_context(const char *role, const char *content);
void agent_loop_set_last_response(const char *text);
void agent_loop_notify_turn_done(void);
void agent_loop_cancel_current_turn(void);
bool agent_loop_turn_cancelled(void);
bool agent_loop_in_tool_loop(void);

#ifdef __cplusplus
}
#endif

#endif /* __AGENT_LOOP_H__ */
