/**
 * @file agent_loop.c
 * @brief Agent main loop with inner tool-use iteration for your_chat_bot
 * @version 0.4
 * @copyright Copyright (c) 2021-2026 Tuya Inc. All Rights Reserved.
 */

#include "agent_loop.h"
#include "context_builder.h"
#include "duckyclaw_config.h"
#include "duckyclaw_chat.h"
#include "tool_files.h"

#include "cJSON.h"
#include "tal_api.h"
#include "tal_mutex.h"
#include "tal_semaphore.h"
#include <stdint.h>
#include <string.h>

#include "sys_bus.h"
#include "app_im.h"
#include "ai_agent.h"
#include "ai_chat_main.h"
#include "tuya_cloud_types.h"
#include "tuya_error_code.h"
#include "ai_mcp_server.h"

typedef struct {
    SEM_HANDLE   sem;
    MUTEX_HANDLE lock;
    bool         active;
    bool         cancel_requested;
    bool         tool_called;
    bool         tool_call_ok;
    char         tool_result[TOOL_RESULT_BUF_SIZE];
} turn_state_t;

static THREAD_HANDLE s_agent_loop_thread = NULL;
static char         *s_total_prompt      = NULL;
static MUTEX_HANDLE  s_history_mutex     = NULL;
static cJSON        *s_history_json      = NULL;
static turn_state_t  s_turn              = {0};
static char         *s_last_response     = NULL;
static MUTEX_HANDLE  s_last_response_lock = NULL;
static volatile bool s_in_tool_loop      = false;

static char s_active_channel[16] = {0};
static char s_active_chat_id[96] = {0};

static const char *__json_get_string(const cJSON *item)
{
    if (item == NULL || !cJSON_IsString(item) || item->valuestring == NULL) {
        return NULL;
    }
    return item->valuestring;
}

static void __agent_send_to_user(const char *msg)
{
    if (!msg || msg[0] == '\0') {
        return;
    }
    duckyclaw_route_response(s_active_channel, s_active_chat_id, msg);
}

OPERATE_RET build_current_context(const char *role, const char *content)
{
    if (!s_history_mutex || !s_history_json) {
        return OPRT_INVALID_PARM;
    }

    tal_mutex_lock(s_history_mutex);

    cJSON *entry = cJSON_CreateObject();
    if (!entry) {
        tal_mutex_unlock(s_history_mutex);
        return OPRT_MALLOC_FAILED;
    }

    int count = cJSON_GetArraySize(s_history_json);
    if (count >= DUCKY_CLAW_HISTORY_MAX_COUNT) {
        cJSON_DeleteItemFromArray(s_history_json, 0);
    }

    cJSON_AddStringToObject(entry, "role", role);
    cJSON_AddStringToObject(entry, "content", content);
    cJSON_AddItemToArray(s_history_json, entry);

    tal_mutex_unlock(s_history_mutex);
    return OPRT_OK;
}

bool agent_loop_in_tool_loop(void)
{
    return s_in_tool_loop;
}

void agent_loop_set_last_response(const char *text)
{
    if (!s_last_response || !s_last_response_lock || !text) {
        return;
    }
    tal_mutex_lock(s_last_response_lock);
    strncpy(s_last_response, text, LAST_RESPONSE_MAX - 1);
    s_last_response[LAST_RESPONSE_MAX - 1] = '\0';
    tal_mutex_unlock(s_last_response_lock);
}

void agent_loop_notify_turn_done(void)
{
    if (s_turn.sem) {
        tal_semaphore_post(s_turn.sem);
    }
}

void agent_loop_cancel_current_turn(void)
{
    bool should_wake = false;

    if (s_turn.lock) {
        tal_mutex_lock(s_turn.lock);
        if (s_turn.active) {
            s_turn.cancel_requested = true;
            s_turn.tool_called = false;
            s_turn.tool_call_ok = false;
            s_turn.tool_result[0] = '\0';
            should_wake = true;
        }
        tal_mutex_unlock(s_turn.lock);
    }

    if (should_wake && s_last_response && s_last_response_lock) {
        tal_mutex_lock(s_last_response_lock);
        s_last_response[0] = '\0';
        tal_mutex_unlock(s_last_response_lock);
    }

    if (should_wake && s_turn.sem) {
        PR_NOTICE("Agent turn cancelled by newer user input");
        tal_semaphore_post(s_turn.sem);
    }
}

bool agent_loop_turn_cancelled(void)
{
    bool cancelled = false;

    if (s_turn.lock) {
        tal_mutex_lock(s_turn.lock);
        cancelled = s_turn.cancel_requested;
        tal_mutex_unlock(s_turn.lock);
    }
    return cancelled;
}

static void __build_and_send(const char *content, bool is_tool, bool summarize)
{
    memset(s_total_prompt, 0, DUCKY_CLAW_CONTEXT_BUF_SIZE);
    size_t off = 0;

    if (!is_tool) {
        off = context_build_system_prompt(s_total_prompt, DUCKY_CLAW_CONTEXT_BUF_SIZE);
        if (off == 0) {
            PR_ERR("context_build_system_prompt failed");
            return;
        }
    }

    tal_mutex_lock(s_history_mutex);
    int count = cJSON_GetArraySize(s_history_json);
    if (count > 0) {
        off += snprintf(s_total_prompt + off, DUCKY_CLAW_CONTEXT_BUF_SIZE - off,
                        "\r\n\n# Recent Memory History\r\n");
        for (int j = 0; j < count; j++) {
            cJSON      *e    = cJSON_GetArrayItem(s_history_json, j);
            const char *role = __json_get_string(cJSON_GetObjectItem(e, "role"));
            const char *text = __json_get_string(cJSON_GetObjectItem(e, "content"));
            if (role && text) {
                off += snprintf(s_total_prompt + off, DUCKY_CLAW_CONTEXT_BUF_SIZE - off,
                                "\n- %s: %s", role, text);
            }
        }
    }
    tal_mutex_unlock(s_history_mutex);

    const char *header;
    if (summarize) {
        header = "\n\n# Maximum Iterations Reached\n"
                 "Summarise results and reply to the user. No more tool calls.\n"
                 "Last tool result:\n";
    } else if (is_tool) {
        header = "\n\n# Tool Execution Result\n"
                 "Review the tool result. If correct, reply to user. "
                 "If failed, retry with corrected parameters.\n"
                 "Tool result:\n";
    } else {
        header = "\n\n# User Content\r\n";
    }

    size_t needed = strlen(content) + strlen(header) + 1;
    if (off + needed > DUCKY_CLAW_CONTEXT_BUF_SIZE) {
        PR_ERR("Prompt buffer overflow");
        return;
    }
    off += snprintf(s_total_prompt + off, DUCKY_CLAW_CONTEXT_BUF_SIZE - off,
                    "%s%s", header, content);

    duckyclaw_chat_prepare_response();
    ai_agent_send_text(s_total_prompt);
}

static void agent_loop_task(void *arg)
{
    (void)arg;
    PR_INFO("Agent loop task started");

    while (1) {
        tal_system_sleep(50);

        sys_msg_t in = {0};
        if (sys_bus_pop_inbound(&in, UINT32_MAX) != OPRT_OK) {
            continue;
        }
        if (!in.content || !s_total_prompt) {
            claw_free(in.content);
            continue;
        }

        strncpy(s_active_channel, in.channel, sizeof(s_active_channel) - 1);
        strncpy(s_active_chat_id, in.chat_id, sizeof(s_active_chat_id) - 1);
        app_im_set_target(in.channel, in.chat_id);

        PR_INFO("===== AGENT TURN START channel=%s =====", in.channel);
        PR_DEBUG("user input: %.80s", in.content);

        build_current_context("user", in.content);

        int   iteration   = 0;
        char *cur_content = in.content;
        s_in_tool_loop    = false;

        if (s_turn.lock) {
            tal_mutex_lock(s_turn.lock);
            s_turn.active = true;
            s_turn.cancel_requested = false;
            tal_mutex_unlock(s_turn.lock);
        }

        if (s_last_response && s_last_response_lock) {
            tal_mutex_lock(s_last_response_lock);
            s_last_response[0] = '\0';
            tal_mutex_unlock(s_last_response_lock);
        }

        while (tal_semaphore_wait(s_turn.sem, 0) == OPRT_OK) {
            PR_WARN("Drained stale semaphore before new turn");
        }

        while (iteration < TOOL_LOOP_MAX) {
            PR_INFO("--- LLM call iteration=%d ---", iteration + 1);

            if (strcmp(s_active_channel, SYS_CHAN_VOICE) != 0 &&
                strcmp(s_active_channel, SYS_CHAN_CRON) != 0) {
                __agent_send_to_user("DuckyHome is working...");
            }

            if (s_turn.lock) {
                tal_mutex_lock(s_turn.lock);
                s_turn.tool_called  = false;
                s_turn.tool_call_ok = false;
                s_turn.tool_result[0] = '\0';
                tal_mutex_unlock(s_turn.lock);
            }

            bool is_last = (iteration == TOOL_LOOP_MAX - 1);
            __build_and_send(cur_content, s_in_tool_loop, is_last);

            OPERATE_RET wait_rt = tal_semaphore_wait(s_turn.sem, TURN_WAIT_MS);
            if (wait_rt != OPRT_OK) {
                PR_WARN("Turn wait timeout/error (rt=%d)", wait_rt);
                break;
            }

            if (agent_loop_turn_cancelled()) {
                PR_NOTICE("Discarding cancelled agent turn");
                break;
            }

            bool called  = false;
            bool call_ok = false;
            char result_copy[TOOL_RESULT_BUF_SIZE];

            if (s_turn.lock) {
                tal_mutex_lock(s_turn.lock);
                called = s_turn.tool_called;
                call_ok = s_turn.tool_call_ok;
                strncpy(result_copy, s_turn.tool_result, TOOL_RESULT_BUF_SIZE - 1);
                result_copy[TOOL_RESULT_BUF_SIZE - 1] = '\0';
                tal_mutex_unlock(s_turn.lock);
            }

            if (!called || is_last || call_ok) {
                if (s_last_response && s_last_response_lock) {
                    tal_mutex_lock(s_last_response_lock);
                    /* Voice text has already been streamed to the screen and
                     * TTS player. Routing it again would start a second AI
                     * request and repeat the answer. */
                    if (s_last_response[0] != '\0' &&
                        strcmp(s_active_channel, SYS_CHAN_VOICE) != 0) {
                        __agent_send_to_user(s_last_response);
                    } else if (s_last_response[0] != '\0') {
                        PR_DEBUG("Voice response already delivered; skip reroute");
                    }
                    tal_mutex_unlock(s_last_response_lock);
                }
                break;
            }

            cur_content    = result_copy;
            s_in_tool_loop = true;
            iteration++;
        }

        s_in_tool_loop = false;
        if (s_turn.lock) {
            tal_mutex_lock(s_turn.lock);
            s_turn.active = false;
            s_turn.cancel_requested = false;
            tal_mutex_unlock(s_turn.lock);
        }
        PR_INFO("===== AGENT TURN END iterations=%d =====", iteration + 1);
        claw_free(in.content);
    }
}

static OPERATE_RET agent_loop_init_evt_cb(void *data)
{
    (void)data;
    OPERATE_RET rt = OPRT_OK;

    if (s_agent_loop_thread) {
        return OPRT_OK;
    }

#if defined(ENABLE_EXT_RAM) && (ENABLE_EXT_RAM == 1)
    s_total_prompt = tal_psram_malloc(DUCKY_CLAW_CONTEXT_BUF_SIZE);
#else
    s_total_prompt = tal_malloc(DUCKY_CLAW_CONTEXT_BUF_SIZE);
#endif
    if (!s_total_prompt) {
        return OPRT_MALLOC_FAILED;
    }
    memset(s_total_prompt, 0, DUCKY_CLAW_CONTEXT_BUF_SIZE);

    s_history_json = cJSON_CreateArray();
    if (!s_history_json) {
        return OPRT_MALLOC_FAILED;
    }

    TUYA_CALL_ERR_RETURN(tal_mutex_create_init(&s_history_mutex));
    TUYA_CALL_ERR_RETURN(tal_mutex_create_init(&s_turn.lock));
    TUYA_CALL_ERR_RETURN(tal_semaphore_create_init(&s_turn.sem, 0, 1));

#if defined(ENABLE_EXT_RAM) && (ENABLE_EXT_RAM == 1)
    s_last_response = tal_psram_malloc(LAST_RESPONSE_MAX);
#else
    s_last_response = tal_malloc(LAST_RESPONSE_MAX);
#endif
    if (!s_last_response) {
        return OPRT_MALLOC_FAILED;
    }
    memset(s_last_response, 0, LAST_RESPONSE_MAX);
    TUYA_CALL_ERR_RETURN(tal_mutex_create_init(&s_last_response_lock));

    /* Note: SDK provides no set_tool_exec_hook API.
     * Tool results arrive via streaming AI response (AI_USER_EVT_TEXT_STREAM_*)
     * and are handled by duckyclaw_chat.c. Without a hook, inner tool-loop
     * iterations are not triggered, but single-turn tool execution works. */

    THREAD_CFG_T thrd_param = {0};
    thrd_param.stackDepth   = DUCKY_CLAW_AGENT_STACK;
    thrd_param.priority     = THREAD_PRIO_1;
    thrd_param.thrdname     = "agent_loop";
#if defined(ENABLE_EXT_RAM) && (ENABLE_EXT_RAM == 1)
    thrd_param.psram_mode = 1;
#endif
    TUYA_CALL_ERR_RETURN(tal_thread_create_and_start(&s_agent_loop_thread, NULL, NULL,
                                                      agent_loop_task, NULL, &thrd_param));

    PR_INFO("Agent loop initialized, free heap=%d", tal_system_get_free_heap_size());
    return rt;
}

OPERATE_RET agent_loop_init(void)
{
    return tal_event_subscribe(EVENT_MQTT_CONNECTED, "agent_loop_init",
                               agent_loop_init_evt_cb, SUBSCRIBE_TYPE_EMERGENCY);
}
