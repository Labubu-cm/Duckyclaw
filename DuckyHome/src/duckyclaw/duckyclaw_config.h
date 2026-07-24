/**
 * @file duckyclaw_config.h
 * @brief DuckyClaw agent engine compile-time configuration for your_chat_bot
 * @version 0.1
 * @copyright Copyright (c) 2021-2026 Tuya Inc. All Rights Reserved.
 */

#ifndef DUCKYCLAW_CONFIG_H
#define DUCKYCLAW_CONFIG_H

#ifdef __cplusplus
extern "C" {
#endif

#ifndef DUCKY_CLAW_AGENT_STACK
#ifndef CONFIG_DUCKY_CLAW_AGENT_STACK
#define DUCKY_CLAW_AGENT_STACK        (24 * 1024)
#else
#define DUCKY_CLAW_AGENT_STACK        CONFIG_DUCKY_CLAW_AGENT_STACK
#endif
#endif

#ifndef DUCKY_CLAW_CONTEXT_BUF_SIZE
#ifndef CONFIG_DUCKY_CLAW_CONTEXT_BUF_SIZE
#define DUCKY_CLAW_CONTEXT_BUF_SIZE   (32 * 1024)
#else
#define DUCKY_CLAW_CONTEXT_BUF_SIZE   CONFIG_DUCKY_CLAW_CONTEXT_BUF_SIZE
#endif
#endif

#ifndef CONFIG_DUCKY_CLAW_HISTORY_MAX_COUNT
#define DUCKY_CLAW_HISTORY_MAX_COUNT  10
#else
#define DUCKY_CLAW_HISTORY_MAX_COUNT  CONFIG_DUCKY_CLAW_HISTORY_MAX_COUNT
#endif

#define STREAM_DATA_MAX_LEN           (16 * 1024)
#define LAST_RESPONSE_MAX             (16 * 1024)
#define TOOL_RESULT_BUF_SIZE          (512)
#define TOOL_LOOP_MAX                 10
#define TURN_WAIT_MS                  (120 * 1000)

#ifndef SYS_BUS_OUTBOUND_STACK_SIZE
#ifndef CONFIG_SYS_BUS_OUTBOUND_STACK_SIZE
#define SYS_BUS_OUTBOUND_STACK_SIZE   (8 * 1024)
#else
#define SYS_BUS_OUTBOUND_STACK_SIZE   CONFIG_SYS_BUS_OUTBOUND_STACK_SIZE
#endif
#endif

#define SYS_CHAN_VOICE                "voice"

#ifndef CRON_THREAD_STACK
#ifndef CONFIG_CRON_THREAD_STACK
#define CRON_THREAD_STACK             (6 * 1024)
#else
#define CRON_THREAD_STACK             CONFIG_CRON_THREAD_STACK
#endif
#endif

#define CLAW_CRON_MAX_JOBS            8
#define CLAW_CRON_CHECK_INTERVAL_MS   10000

#include "app_base_config.h"

#ifdef __cplusplus
}
#endif

#endif /* DUCKYCLAW_CONFIG_H */
