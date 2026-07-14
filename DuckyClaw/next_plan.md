# next_plan.md — DuckyClaw Agent 引擎集成到 your_chat_bot 详细执行计划

> **输出文件**: `d:\Tuya\DuckyClaw\next_plan.md`
> **状态**: 待执行
> **最后更新**: 2026-06-08

---

## 0. 背景与目标

### 当前状态

| 项目 | 路径 | 功能 |
|------|------|------|
| your_chat_bot | `TuyaOpen/apps/tuya.ai/your_chat_bot/` | 语音聊天机器人：MIC → Tuya Cloud ASR → TTS + LCD 显示 |
| DuckyClaw | `d:\Tuya\DuckyClaw\`（仓库根目录） | 自主 AI Agent：IM 输入 → Agent 循环 → 工具调用 → 回复 |

### 目标

将 DuckyClaw 的 **Agent 引擎**（agent loop + context builder + 消息总线 + 工具系统）嵌入 your_chat_bot，实现：

```
[语音] → MIC → Tuya Cloud ASR
                    ↓
         voice_bridge → DuckyClaw Agent 循环
                    ↓                    ↓ (工具调用)
         TTS + LCD ← 回复 ←       硬件/PWM/舵机
```

### 为什么选 DuckyClaw 而非 MiniClaw

| 对比维度 | DuckyClaw | MiniClaw (mimiclaw) |
|----------|-----------|---------------------|
| LLM 通道 | `ai_agent_send_text()` → Tuya Cloud | 直连 Anthropic/OpenAI API |
| SDK 兼容 | 已对齐 TuyaOpen SDK | 独立 http_client |
| 与 your_chat_bot 共享 | 相同 `ai_chat_main` 框架 | 完全独立的 LLM 管道 |
| 额外内存开销 | ~68 KB PSRAM + ~28 KB SRAM | ~120+ KB PSRAM（含 Discord 64KB RX buf） |

### 内存安全性

| 资源 | your_chat_bot | +DuckyClaw | 判断 |
|------|:---:|:---:|:---:|
| PSRAM 使用 | ~193 KB | ~261 KB | ✅ 4~8 MB 总容量，安全 |
| 内部 SRAM 栈 | ~46.5 KB | ~74.5 KB | ✅ ~340 KB 剩余，安全 |
| 内部 SRAM 堆 | ~390 KB | ~340 KB | ✅ 足够 FreeRTOS 动态分配 |

---

## 1. 第零步：创建集成开关与目录结构

### 1.1 修改 your_chat_bot 的 Kconfig

**文件**: `TuyaOpen/apps/tuya.ai/your_chat_bot/Kconfig`

在 `menu "configure app (your_chat_bot) "` 块内，`config TUYA_PRODUCT_ID` 之前添加：

```
    config ENABLE_DUCKYCLAW_AGENT
        bool "Enable DuckyClaw Agent Engine"
        default n
        help
            Integrates DuckyClaw's autonomous agent loop (tool-use iteration,
            sys_bus message routing, context building, persistent memory,
            cron service, and skills) into your_chat_bot.
            When disabled, your_chat_bot runs in its original voice-chat-only mode.
```

### 1.2 新建目录结构

在 `TuyaOpen/apps/tuya.ai/your_chat_bot/src/` 下创建：

```
src/
└── duckyclaw/               ← 所有 DuckyClaw 移植文件的根目录
    ├── agent/
    │   ├── agent_loop.c     ← 从 DuckyClaw/agent/ 复制
    │   ├── agent_loop.h
    │   ├── context_builder.c
    │   ├── context_builder.h
    │   ├── voice_bridge.c   ← 新建：ASR → sys_bus 桥接
    │   └── voice_bridge.h
    ├── bus/
    │   ├── sys_bus.c        ← 从 DuckyClaw/src/sys_bus.c 复制
    │   └── sys_bus.h        ← 从 DuckyClaw/include/sys_bus.h 复制
    ├── tools/
    │   ├── tool_files.c     ← 从 DuckyClaw/tools/ 复制（必需）
    │   ├── tool_files.h
    │   ├── tool_cron.c      ← 从 DuckyClaw/tools/ 复制（推荐）
    │   ├── tool_cron.h
    │   ├── tools_register.c ← 从 DuckyClaw/tools/ 复制（裁剪版）
    │   └── tools_register.h
    ├── memory/
    │   ├── memory_manager.c ← 从 DuckyClaw/memory/ 复制
    │   └── memory_manager.h
    ├── skills/
    │   ├── skill_loader.c   ← 从 DuckyClaw/skills/ 复制
    │   └── skill_loader.h
    ├── cron_service/
    │   ├── cron_service.c   ← 从 DuckyClaw/cron_service/ 复制（可选）
    │   └── cron_service.h
    ├── duckyclaw_config.h   ← 新建：集中管理 DuckyClaw 的 #define
    ├── duckyclaw_chat.c     ← 新建：替代 ducky_claw_chat.c，适配 your_chat_bot
    └── duckyclaw_chat.h
```

---

## 2. 第一步：复制文件并建立编译框架

### 2.1 创建 `duckyclaw_config.h`

**新文件**: `TuyaOpen/apps/tuya.ai/your_chat_bot/src/duckyclaw/duckyclaw_config.h`

```c
/**
 * @file duckyclaw_config.h
 * @brief DuckyClaw agent engine compile-time configuration.
 *
 * All tunable buffer/stack sizes are centralized here.
 * Override via Kconfig (CONFIG_DUCKY_CLAW_*) or keep defaults.
 */

#ifndef DUCKYCLAW_CONFIG_H
#define DUCKYCLAW_CONFIG_H

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Agent loop ---- */
#ifndef CONFIG_DUCKY_CLAW_AGENT_STACK
#define DUCKY_CLAW_AGENT_STACK        (24 * 1024)   /* agent loop thread stack */
#endif

#ifndef CONFIG_DUCKY_CLAW_CONTEXT_BUF_SIZE
#define DUCKY_CLAW_CONTEXT_BUF_SIZE   (32 * 1024)   /* full prompt buffer */
#endif

#ifndef CONFIG_DUCKY_CLAW_HISTORY_MAX_COUNT
#define DUCKY_CLAW_HISTORY_MAX_COUNT  10            /* sliding window entries */
#endif

/* ---- Stream buffer (AI text accumulation) ---- */
#define STREAM_DATA_MAX_LEN           (16 * 1024)

/* ---- Last response buffer ---- */
#define LAST_RESPONSE_MAX             (16 * 1024)

/* ---- Tool result buffer ---- */
#define TOOL_RESULT_BUF_SIZE          (512)

/* ---- Inner loop ---- */
#define TOOL_LOOP_MAX                 10
#define TURN_WAIT_MS                  (120 * 1000)

/* ---- sys_bus ---- */
#ifndef CONFIG_SYS_BUS_OUTBOUND_STACK_SIZE
#define SYS_BUS_OUTBOUND_STACK_SIZE   (8 * 1024)
#endif

/* ---- Voice bridge ---- */
#define SYS_CHAN_VOICE                "voice"

/* ---- Cron ---- */
#ifndef CONFIG_CRON_THREAD_STACK
#define CRON_THREAD_STACK             (6 * 1024)
#endif
#define CLAW_CRON_MAX_JOBS            8
#define CLAW_CRON_CHECK_INTERVAL_MS   10000

/* ---- Memory ---- */
#define CLAW_MEMORY_DIR               "memory"
#define CLAW_MEMORY_FILE              "MEMORY.md"

/* ---- Skills ---- */
#define CLAW_SKILLS_DIR               "skills"

/* ---- Filesystem ---- */
#define CLAW_SKILLS_PREFIX            CLAW_SKILLS_DIR "/"

#include "app_base_config.h"   /* claw_malloc/claw_free/claw_fopen etc. */

#ifdef __cplusplus
}
#endif

#endif /* DUCKYCLAW_CONFIG_H */
```

### 2.2 复制 `sys_bus.c` 和 `sys_bus.h`

**源文件**:
- `d:\Tuya\DuckyClaw\src\sys_bus.c` → `your_chat_bot/src/duckyclaw/bus/sys_bus.c`
- `d:\Tuya\DuckyClaw\include\sys_bus.h` → `your_chat_bot/src/duckyclaw/bus/sys_bus.h`

**需要修改的地方**（在 sys_bus.c 中）:

1. 将 `#include "sys_bus.h"` 改为 `#include "bus/sys_bus.h"`（如果使用相对路径）
2. 或者通过 CMake 的 `target_include_directories` 解决，无需改动
3. 删除对 `app_im.h` 的依赖（`sys_bus.c` 中不直接引用 app_im，只使用 channel name 宏和 sender callback）
4. 确认 `SYS_BUS_OUTBOUND_STACK_SIZE` 引用 `duckyclaw_config.h` 中的定义

**sys_bus.h 需要的 channel 宏**（直接写在 sys_bus.h 中，不依赖 IM）：

```c
/* Channel names — defined here (instead of im_config.h) for standalone usage */
#define SYS_CHAN_OFF       "OFF"
#define SYS_CHAN_TELEGRAM  "telegram"
#define SYS_CHAN_DISCORD   "discord"
#define SYS_CHAN_FEISHU    "feishu"
#define SYS_CHAN_WEIXIN    "weixin"
#define SYS_CHAN_QQBOT     "qqbot"
#define SYS_CHAN_WS        "ws"
#define SYS_CHAN_ACP       "acp"
#define SYS_CHAN_CRON      "cron"
#define SYS_CHAN_HEARTBEAT "heartbeat"
#define SYS_CHAN_SYSTEM    "system"
#define SYS_CHAN_VOICE     "voice"      /* ← 新增：语音输入通道 */
```

### 2.3 复制 `agent_loop.c` 和 `agent_loop.h`

**源文件**:
- `d:\Tuya\DuckyClaw\agent\agent_loop.c` → `your_chat_bot/src/duckyclaw/agent/agent_loop.c`
- `d:\Tuya\DuckyClaw\agent\agent_loop.h` → `your_chat_bot/src/duckyclaw/agent/agent_loop.h`

**需要修改的地方**:

1. **`#include` 路径调整**（改为引用 duckyclaw/ 内的副本）:
   ```c
   // 原:
   #include "agent_loop.h"
   #include "context_builder.h"
   #include "tool_files.h"
   #include "sys_bus.h"
   #include "app_im.h"
   #include "ai_agent.h"
   #include "ai_chat_main.h"
   #include "ai_mcp_server.h"

   // 改为:
   #include "agent/agent_loop.h"
   #include "agent/context_builder.h"
   #include "tools/tool_files.h"
   #include "bus/sys_bus.h"
   #include "duckyclaw/duckyclaw_chat.h"   /* 提供 app_im_bot_send_message 替代 */
   #include "ai_agent.h"
   #include "ai_chat_main.h"
   #include "ai_mcp_server.h"
   ```

2. **替换 `app_im_bot_send_message`**:
   agent_loop.c 在两个地方调用此函数:
   - Line 433: `app_im_bot_send_message("DuckyClaw is working...");`
   - Line 486: `app_im_bot_send_message(s_last_response);`

   在 agent_loop.c 顶部的 `#include` 后面加条件宏：
   ```c
   #if defined(ENABLE_DUCKYCLAW_AGENT) && (ENABLE_DUCKYCLAW_AGENT == 1)
   /* voice_chatbot mode: send via ai_agent (triggers TTS + LCD) */
   #define agent_send_to_user(msg)  duckyclaw_chat_send_response(msg)
   #else
   /* original DuckyClaw mode: send via IM */
   #define agent_send_to_user(msg)  app_im_bot_send_message(msg)
   #endif
   ```

   然后将两处 `app_im_bot_send_message(...)` 替换为 `agent_send_to_user(...)`.

3. **替换 `app_im_set_target`**:
   agent_loop.c line 400: `app_im_set_target(in.channel, in.chat_id);`

   在 voice 模式下不需要，加条件编译：
   ```c
   #if !defined(ENABLE_DUCKYCLAW_AGENT) || (ENABLE_DUCKYCLAW_AGENT == 0)
       app_im_set_target(in.channel, in.chat_id);
   #endif
   ```

### 2.4 复制 `context_builder.c` 和 `context_builder.h`

**源文件**:
- `d:\Tuya\DuckyClaw\agent\context_builder.c` → `your_chat_bot/src/duckyclaw/agent/context_builder.c`
- `d:\Tuya\DuckyClaw\agent\context_builder.h` → `your_chat_bot/src/duckyclaw/agent/context_builder.h`

**需要修改的地方**:

1. `#include` 路径:
   ```c
   #include "agent/context_builder.h"
   #include "tools/tool_files.h"
   #include "memory/memory_manager.h"
   #include "skills/skill_loader.h"
   ```

2. **修改系统提示词**（`context_build_system_prompt` 函数中）:
   将原始 DuckyClaw 的提示词替换为语音助手版本：
   ```c
   "# DuckyClaw Voice Assistant\n\n"
   "You are DuckyClaw, a voice-activated personal AI assistant running on a TuyaOpen device.\n"
   "You communicate through Voice (microphone/speaker) and a small LCD screen.\n"
   "You have direct access to hardware through tools.\n\n"
   "## Critical Rules\n"
   "- Be helpful, accurate, and concise.\n"
   "- Keep spoken responses under 50 words for voice friendliness.\n"
   "- ALWAYS call tools when needed — never guess or hallucinate.\n"
   "- Reply in the same language the user used.\n"
   "- If a tool fails, analyze the error and retry with corrected parameters.\n"
   ```

### 2.5 复制工具文件

**从 DuckyClaw/tools/ 复制到 your_chat_bot/src/duckyclaw/tools/**:

| 文件 | 理由 |
|------|------|
| `tool_files.c/h` | ✅ 必需 — agent loop 依赖 `build_current_context` 中的 tool_files 引用 |
| `tools_register.c/h` | ✅ 必需 — 工具注册入口 |
| `tool_cron.c/h` | ⚡ 推荐 — 定时提醒功能 |
| `tool_hw.c/h` | ⚡ 推荐 — 如果 T5AI 有 GPIO/LED/舵机 |
| `tool_openclaw_ctrl.c/h` | ❌ 跳过 — 仅用于 memory reset，非核心 |
| `tool_exec.c/h` | ❌ 跳过 — 仅 Linux 平台 |
| `tool_lua.c/h` | ❌ 跳过 — 非必需，除非启用 Lua |

**tools_register.c 需要裁剪**：

```c
// 精简后的 tool_registry_init() 内注册部分：
#if defined(ENABLE_DUCKYCLAW_AGENT) && (ENABLE_DUCKYCLAW_AGENT == 1)
    tool_files_register();
    tool_cron_register();
    #if defined(ENABLE_HARDWARE_MCP) && (ENABLE_HARDWARE_MCP == 1)
    tool_hw_register();
    #endif
#endif
```

### 2.6 复制 memory_manager 和 skill_loader

**memory_manager**:
- `d:\Tuya\DuckyClaw\memory\memory_manager.c` → `your_chat_bot/src/duckyclaw/memory/memory_manager.c`
- `d:\Tuya\DuckyClaw\memory\memory_manager.h` → `your_chat_bot/src/duckyclaw/memory/memory_manager.h`
- 修改 `#include` 路径引用 `tools/tool_files.h`

**skill_loader**:
- `d:\Tuya\DuckyClaw\skills\skill_loader.c` → `your_chat_bot/src/duckyclaw/skills/skill_loader.c`
- `d:\Tuya\DuckyClaw\skills\skill_loader.h` → `your_chat_bot/src/duckyclaw/skills/skill_loader.h`
- 修改 `#include` 路径

### 2.7 复制 cron_service（可选但推荐）

- `d:\Tuya\DuckyClaw\cron_service\cron_service.c` → `your_chat_bot/src/duckyclaw/cron_service/cron_service.c`
- `d:\Tuya\DuckyClaw\cron_service\cron_service.h` → `your_chat_bot/src/duckyclaw/cron_service/cron_service.h`
- 修改 `#include` 路径引用 `tools/tool_files.h` 和 `bus/sys_bus.h`

---

## 3. 第二步：创建 voice_bridge.c/h（核心创新）

### 3.1 voice_bridge.h

**新文件**: `TuyaOpen/apps/tuya.ai/your_chat_bot/src/duckyclaw/agent/voice_bridge.h`

```c
/**
 * @file voice_bridge.h
 * @brief Bridges your_chat_bot's ASR (voice) events into DuckyClaw's sys_bus.
 *
 * When the user speaks, Tuya Cloud ASR produces text. voice_bridge routes that
 * text into the agent loop's message queue just like any other IM channel.
 */

#ifndef VOICE_BRIDGE_H
#define VOICE_BRIDGE_H

#include "tuya_cloud_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Push ASR-recognized text into the agent's inbound message queue.
 *
 * @param asr_text  Null-terminated ASR text (caller retains ownership;
 *                  this function makes an internal copy).
 * @return OPRT_OK on success, error code otherwise.
 */
OPERATE_RET voice_bridge_push_asr(const char *asr_text);

/**
 * @brief Initialize the voice bridge.
 *
 * Must be called after sys_bus_init() and before the agent loop starts.
 *
 * @return OPRT_OK on success.
 */
OPERATE_RET voice_bridge_init(void);

#ifdef __cplusplus
}
#endif

#endif /* VOICE_BRIDGE_H */
```

### 3.2 voice_bridge.c

**新文件**: `TuyaOpen/apps/tuya.ai/your_chat_bot/src/duckyclaw/agent/voice_bridge.c`

```c
/**
 * @file voice_bridge.c
 * @brief Implementation: bridges ASR → sys_bus → agent loop.
 */

#include "agent/voice_bridge.h"
#include "bus/sys_bus.h"
#include "duckyclaw/duckyclaw_config.h"

#include "tal_api.h"
#include "tal_log.h"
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
    msg.channel[sizeof(msg.channel) - 1] = '\0';
    strncpy(msg.chat_id, "local", sizeof(msg.chat_id) - 1);
    msg.content = copy;  /* ownership transferred */

    OPERATE_RET rt = sys_bus_push_inbound(&msg);
    if (rt != OPRT_OK) {
        PR_ERR("voice_bridge: sys_bus_push_inbound failed (rt=%d)", rt);
        claw_free(copy);
        return rt;
    }

    PR_DEBUG("voice_bridge: pushed ASR text to agent loop (len=%u)", (unsigned)len);
    return OPRT_OK;
}
```

### 3.3 数据流

```
用户说话 → MIC → Tuya Cloud ASR
                       ↓
              AI_USER_EVT_ASR_OK (app_chat_bot.c 事件回调)
                       ↓
              AI_NOTIFY_TEXT_T.data = "打开灯"
                       ↓
              voice_bridge_push_asr("打开灯")
                       ↓
              sys_msg_t{channel="voice", chat_id="local", content="打开灯"}
                       ↓
              sys_bus_push_inbound(&msg)
                       ↓
              agent_loop_task: sys_bus_pop_inbound() 解除阻塞
                       ↓
              [Agent 循环: 构建 prompt → ai_agent_send_text → 等待 AI 回复]
                       ↓
              AI 回复 → agent_loop_set_last_response → TTS + LCD
```

---

## 4. 第三步：创建 duckyclaw_chat.c/h（Agent 回复 → TTS + LCD）

### 4.1 duckyclaw_chat.h

**新文件**: `TuyaOpen/apps/tuya.ai/your_chat_bot/src/duckyclaw/duckyclaw_chat.h`

```c
/**
 * @file duckyclaw_chat.h
 * @brief DuckyClaw chat integration for your_chat_bot.
 *
 * Replaces ducky_claw_chat.c from the standalone DuckyClaw project.
 * Handles AI streaming events and bridges responses to TTS + LCD.
 */

#ifndef DUCKYCLAW_CHAT_H
#define DUCKYCLAW_CHAT_H

#include "tuya_cloud_types.h"
#include "ai_chat_main.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize the DuckyClaw chat layer.
 *
 * Sets up ai_chat_init with a custom event handler that:
 *   - Captures AI streaming text
 *   - Notifies the agent loop on turn completion (AI_USER_EVT_END)
 *   - Routes final responses to TTS + LCD
 *
 * @return OPRT_OK on success.
 */
OPERATE_RET duckyclaw_chat_init(void);

/**
 * @brief Send text as a response to the user (TTS + LCD).
 *
 * This is the VOICE-mode equivalent of app_im_bot_send_message().
 * It sends text to Tuya Cloud for TTS synthesis and displays on LCD.
 *
 * @param text  Null-terminated response text.
 */
void duckyclaw_chat_send_response(const char *text);

#ifdef __cplusplus
}
#endif

#endif /* DUCKYCLAW_CHAT_H */
```

### 4.2 duckyclaw_chat.c

**新文件**: `TuyaOpen/apps/tuya.ai/your_chat_bot/src/duckyclaw/duckyclaw_chat.c`

```c
/**
 * @file duckyclaw_chat.c
 * @brief AI event handler that bridges cloud AI → agent loop → TTS + LCD.
 *
 * Architecture:
 *   - Cloud AI streams text via AI_USER_EVT_TEXT_STREAM_* events
 *   - This handler accumulates the stream into a buffer
 *   - On AI_USER_EVT_TEXT_STREAM_STOP, stores text in agent loop history
 *   - On AI_USER_EVT_END, notifies agent loop to wake up
 *   - Agent loop calls duckyclaw_chat_send_response() → TTS + LCD
 */

#include "duckyclaw/duckyclaw_chat.h"
#include "duckyclaw/duckyclaw_config.h"
#include "agent/agent_loop.h"

#include "tal_api.h"
#include "tal_log.h"
#include "ai_agent.h"

#include <string.h>

/***********************************************************
 *                     Stream State
 ***********************************************************/
static char    *s_stream_data       = NULL;
static uint32_t s_stream_write_offs = 0;

/***********************************************************
 *                 AI Event Handler
 ***********************************************************/
static void __duckyclaw_chat_event_cb(AI_NOTIFY_EVENT_T *event)
{
    if (!event) return;

    switch (event->type) {

    case AI_USER_EVT_ASR_OK: {
        /* ASR text is handled by voice_bridge_push_asr() in app_chat_bot.c.
         * Do NOT double-push here. */
    } break;

    case AI_USER_EVT_TEXT_STREAM_START: {
        if (!s_stream_data) {
            s_stream_data = (char *)claw_malloc(STREAM_DATA_MAX_LEN);
            if (!s_stream_data) {
                PR_ERR("Failed to allocate stream buffer (%d bytes)", STREAM_DATA_MAX_LEN);
                return;
            }
        }
        memset(s_stream_data, 0, STREAM_DATA_MAX_LEN);
        s_stream_write_offs = 0;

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
        if (!s_stream_data) break;

        AI_NOTIFY_TEXT_T *text = (AI_NOTIFY_TEXT_T *)event->data;
        if (!text || text->datalen == 0 || !text->data) break;

        /* If buffer is about to overflow, flush to LCD now */
        if (s_stream_write_offs + text->datalen >= STREAM_DATA_MAX_LEN) {
            if (!agent_loop_in_tool_loop()) {
                /* Show partial text on LCD (user sees progress) */
#if defined(ENABLE_COMP_AI_DISPLAY) && (ENABLE_COMP_AI_DISPLAY == 1)
                ai_ui_disp_msg(AI_UI_DISP_AI_MSG,
                              (uint8_t *)s_stream_data, s_stream_write_offs);
#endif
            }
            memset(s_stream_data, 0, STREAM_DATA_MAX_LEN);
            s_stream_write_offs = 0;
        }

        memcpy(s_stream_data + s_stream_write_offs, text->data, text->datalen);
        s_stream_write_offs += text->datalen;
    } break;

    case AI_USER_EVT_TEXT_STREAM_STOP: {
        /* Store the complete assistant response in conversation history */
        if (s_stream_data && s_stream_write_offs > 0) {
            s_stream_data[s_stream_write_offs] = '\0';
            build_current_context("assistant", s_stream_data);
        }
    } break;

    case AI_USER_EVT_END: {
        /* The full AI turn is done (text + all MCP tool calls complete).
         * Pass accumulated text to the agent loop and unblock it. */
        if (s_stream_data) {
            agent_loop_set_last_response(s_stream_data);
        }
        agent_loop_notify_turn_done();

        if (s_stream_data) {
            memset(s_stream_data, 0, STREAM_DATA_MAX_LEN);
        }
        s_stream_write_offs = 0;
    } break;

    default:
        break;
    }
}

/***********************************************************
 *                Public API
 ***********************************************************/

OPERATE_RET duckyclaw_chat_init(void)
{
    AI_CHAT_MODE_CFG_T ai_chat_cfg = {
        .default_mode = AI_CHAT_MODE_WAKEUP,
        .default_vol  = 70,
        .evt_cb       = __duckyclaw_chat_event_cb,
    };
    TUYA_CALL_ERR_RETURN(ai_chat_init(&ai_chat_cfg));

#if defined(ENABLE_COMP_AI_MCP) && (ENABLE_COMP_AI_MCP == 1)
    TUYA_CALL_ERR_RETURN(ai_mcp_init());
#endif

    PR_INFO("DuckyClaw chat layer initialized (voice mode)");
    return OPRT_OK;
}

void duckyclaw_chat_send_response(const char *text)
{
    if (!text || text[0] == '\0') return;

    PR_DEBUG("Sending agent response: %.80s", text);

    /* 1) Display on LCD */
#if defined(ENABLE_COMP_AI_DISPLAY) && (ENABLE_COMP_AI_DISPLAY == 1)
    ai_ui_disp_msg(AI_UI_DISP_AI_MSG, (uint8_t *)text, strlen(text));
#endif

    /* 2) Send to Tuya Cloud for TTS synthesis + playback.
     *    ai_agent_send_text() routes through Tuya's NLG → TTS pipeline.
     *    NOTE: Tuya Cloud may rephrase; LCD shows original text. */
    ai_agent_send_text((char *)text);
}
```

---

## 5. 第四步：修改 app_chat_bot.c（集成入口）

### 5.1 修改 include

**文件**: `TuyaOpen/apps/tuya.ai/your_chat_bot/src/app_chat_bot.c`

在现有 include 块末尾添加：

```c
#if defined(ENABLE_DUCKYCLAW_AGENT) && (ENABLE_DUCKYCLAW_AGENT == 1)
#include "duckyclaw/agent/voice_bridge.h"
#include "duckyclaw/bus/sys_bus.h"
#include "duckyclaw/agent/agent_loop.h"
#include "duckyclaw/tools/tools_register.h"
#include "duckyclaw/memory/memory_manager.h"
#include "duckyclaw/skills/skill_loader.h"
#include "duckyclaw/cron_service/cron_service.h"
#include "duckyclaw/duckyclaw_chat.h"
#endif
```

### 5.2 修改 `app_chat_bot_init()`

在 `app_chat_bot_init()` 函数中，**替换**原有的 `ai_chat_init()` 调用（当 DuckyClaw 启用时由 duckyclaw_chat_init 接管），并添加初始化链：

```c
OPERATE_RET app_chat_bot_init(void)
{
    OPERATE_RET rt = OPRT_OK;

#if defined(ENABLE_COMP_AI_DISPLAY) && (ENABLE_COMP_AI_DISPLAY == 1)
#if defined(ENABLE_AI_CHAT_CUSTOM_UI) && (ENABLE_AI_CHAT_CUSTOM_UI == 1)
    TUYA_CALL_ERR_RETURN(app_ai_ui_register());
#endif
#endif

#if defined(ENABLE_DUCKYCLAW_AGENT) && (ENABLE_DUCKYCLAW_AGENT == 1)
    /* ---- DuckyClaw Agent Engine Initialization ---- */

    /* 1. System message bus (must be first — agent loop blocks on it) */
    TUYA_CALL_ERR_RETURN(sys_bus_init());

    /* 2. Voice bridge (allows ASR → sys_bus routing) */
    TUYA_CALL_ERR_RETURN(voice_bridge_init());

    /* 3. DuckyClaw chat layer (AI event handler for agent loop,
     *    replaces the original ai_chat_init call) */
    TUYA_CALL_ERR_RETURN(duckyclaw_chat_init());
#else
    /* Original your_chat_bot mode: standard ai_chat_init with UI handler */
    AI_CHAT_MODE_CFG_T ai_chat_cfg = {
        .default_mode = AI_CHAT_MODE_WAKEUP,
        .default_vol  = 70,
#if defined(ENABLE_COMP_AI_DISPLAY) && (ENABLE_COMP_AI_DISPLAY == 1)
        .evt_cb       = ai_chat_ui_handle_event,
#else
        .evt_cb       = __ai_chat_handle_event,
#endif
    };
    TUYA_CALL_ERR_RETURN(ai_chat_init(&ai_chat_cfg));
#endif

#if defined(ENABLE_COMP_AI_VIDEO) && (ENABLE_COMP_AI_VIDEO == 1)
    // ... 原有 video init ...
#endif

#if defined(ENABLE_COMP_AI_MCP) && (ENABLE_COMP_AI_MCP == 1)
    /* When DuckyClaw is enabled, MCP is initialized inside duckyclaw_chat_init().
     * When disabled, init it here. */
#if !defined(ENABLE_DUCKYCLAW_AGENT) || (ENABLE_DUCKYCLAW_AGENT == 0)
    TUYA_CALL_ERR_RETURN(ai_mcp_init());
#endif
#endif

#if defined(ENABLE_COMP_AI_PICTURE) && (ENABLE_COMP_AI_PICTURE == 1)
    // ... 原有 picture init ...
#endif

#if defined(ENABLE_DUCKYCLAW_AGENT) && (ENABLE_DUCKYCLAW_AGENT == 1)
    /* 4. Tool registry (MCP tools: files, cron, hardware) */
    TUYA_CALL_ERR_RETURN(tool_registry_init());

    /* 5. Persistent memory */
    TUYA_CALL_ERR_RETURN(memory_manager_init());

    /* 6. Skills */
    TUYA_CALL_ERR_RETURN(skill_loader_init());

    /* 7. Cron service (background scheduled tasks) */
    TUYA_CALL_ERR_RETURN(cron_service_init());
    TUYA_CALL_ERR_RETURN(cron_service_start());

    /* 8. Agent loop (starts background thread, blocks on sys_bus) */
    TUYA_CALL_ERR_RETURN(agent_loop_init());

    PR_INFO("DuckyClaw Agent Engine initialized (voice mode)");
#endif

    // Free heap size timer
    tal_sw_timer_create(__printf_free_heap_tm_cb, NULL, &sg_printf_heap_tm);
    tal_sw_timer_start(sg_printf_heap_tm, PRINTF_FREE_HEAP_TTIME, TAL_TIMER_CYCLE);

    // display status update timer
    tal_sw_timer_create(__display_status_tm_cb, NULL, &sg_disp_status_tm);
    tal_sw_timer_start(sg_disp_status_tm, DISP_NET_STATUS_TIME, TAL_TIMER_CYCLE);

    return OPRT_OK;
}
```

### 5.3 修改事件回调（ASR 路由）

**对于 `ENABLE_COMP_AI_DISPLAY` 未定义的情况**（当前 `__ai_chat_handle_event` 是空壳）：

```c
#if !defined(ENABLE_COMP_AI_DISPLAY)
static void __ai_chat_handle_event(AI_NOTIFY_EVENT_T *event)
{
    if (!event) return;

#if defined(ENABLE_DUCKYCLAW_AGENT) && (ENABLE_DUCKYCLAW_AGENT == 1)
    switch (event->type) {
    case AI_USER_EVT_ASR_OK: {
        AI_NOTIFY_TEXT_T *asr = (AI_NOTIFY_TEXT_T *)event->data;
        if (asr && asr->datalen > 0 && asr->data) {
            /* Make a null-terminated copy */
            char *text = (char *)claw_malloc(asr->datalen + 1);
            if (text) {
                memcpy(text, asr->data, asr->datalen);
                text[asr->datalen] = '\0';
                voice_bridge_push_asr(text);
                claw_free(text);
            }
        }
    } break;
    default:
        break;
    }
#else
    (void)event;
#endif
}
#endif
```

**对于 `ENABLE_COMP_AI_DISPLAY=y` 的情况**，使用 wrapper 方案（不修改 ai_components 源码）：

在 `app_chat_bot.c` 顶部添加：

```c
#if defined(ENABLE_DUCKYCLAW_AGENT) && (ENABLE_DUCKYCLAW_AGENT == 1) \
    && defined(ENABLE_COMP_AI_DISPLAY) && (ENABLE_COMP_AI_DISPLAY == 1)
/* Save original UI event handler pointer for wrapper */
static AI_EVENT_CB s_original_ui_evt_cb = NULL;
#endif
```

Wrapper 函数：

```c
#if defined(ENABLE_DUCKYCLAW_AGENT) && (ENABLE_DUCKYCLAW_AGENT == 1) \
    && defined(ENABLE_COMP_AI_DISPLAY) && (ENABLE_COMP_AI_DISPLAY == 1)
static void __duckyclaw_ui_evt_wrapper(AI_NOTIFY_EVENT_T *event)
{
    /* Let UI handle the event first */
    if (s_original_ui_evt_cb) {
        s_original_ui_evt_cb(event);
    }

    /* Then bridge ASR text to the agent */
    if (event && event->type == AI_USER_EVT_ASR_OK) {
        AI_NOTIFY_TEXT_T *asr = (AI_NOTIFY_TEXT_T *)event->data;
        if (asr && asr->datalen > 0 && asr->data) {
            char *text = (char *)claw_malloc(asr->datalen + 1);
            if (text) {
                memcpy(text, asr->data, asr->datalen);
                text[asr->datalen] = '\0';
                voice_bridge_push_asr(text);
                claw_free(text);
            }
        }
    }
}
#endif
```

然后在 `app_chat_bot_init()` 的 `#else` 分支（非 DuckyClaw 模式下）保持原样；在 DuckyClaw 分支中，`duckyclaw_chat_init()` 已经设置了自己的事件回调（`__duckyclaw_chat_event_cb`），它会处理流式文本和 AI_USER_EVT_END。**但是** ASR 事件仍需要在 app_chat_bot.c 级别捕获，因为 `duckyclaw_chat_init` 的事件回调中没有处理 ASR。

**改进方案**：在 `duckyclaw_chat_init()` 的回调中，`AI_USER_EVT_ASR_OK` 也应该桥接到 agent：

修改 `duckyclaw_chat.c` 中的 `AI_USER_EVT_ASR_OK` case：

```c
    case AI_USER_EVT_ASR_OK: {
        /* Route ASR text to the agent via voice bridge */
        AI_NOTIFY_TEXT_T *asr = (AI_NOTIFY_TEXT_T *)event->data;
        if (asr && asr->datalen > 0 && asr->data) {
            char *text = (char *)claw_malloc(asr->datalen + 1);
            if (text) {
                memcpy(text, asr->data, asr->datalen);
                text[asr->datalen] = '\0';
                voice_bridge_push_asr(text);
                claw_free(text);
            }
        }
    } break;
```

这样无论 display 是否启用，ASR 桥接都在一个地方处理，逻辑更干净。

---

## 6. 第五步：修改 CMakeLists.txt

### 6.1 your_chat_bot 的 CMakeLists.txt

**文件**: `TuyaOpen/apps/tuya.ai/your_chat_bot/CMakeLists.txt`

在现有的 `aux_source_directory(${APP_PATH}/src SRC_FILES)` 之后添加：

```cmake
# ===== DuckyClaw Agent Engine =====
if(CONFIG_ENABLE_DUCKYCLAW_AGENT STREQUAL "y")
    # Agent core
    aux_source_directory(${APP_PATH}/src/duckyclaw/agent DUCKYCLAW_AGENT_SRC)
    aux_source_directory(${APP_PATH}/src/duckyclaw/bus DUCKYCLAW_BUS_SRC)
    aux_source_directory(${APP_PATH}/src/duckyclaw/tools DUCKYCLAW_TOOLS_SRC)
    aux_source_directory(${APP_PATH}/src/duckyclaw/memory DUCKYCLAW_MEMORY_SRC)
    aux_source_directory(${APP_PATH}/src/duckyclaw/skills DUCKYCLAW_SKILLS_SRC)
    aux_source_directory(${APP_PATH}/src/duckyclaw/cron_service DUCKYCLAW_CRON_SRC)

    # Collect duckyclaw top-level sources
    aux_source_directory(${APP_PATH}/src/duckyclaw DUCKYCLAW_ROOT_SRC)

    list(APPEND SRC_FILES
        ${DUCKYCLAW_AGENT_SRC}
        ${DUCKYCLAW_BUS_SRC}
        ${DUCKYCLAW_TOOLS_SRC}
        ${DUCKYCLAW_MEMORY_SRC}
        ${DUCKYCLAW_SKILLS_SRC}
        ${DUCKYCLAW_CRON_SRC}
        ${DUCKYCLAW_ROOT_SRC}
    )

    # Add duckyclaw include paths
    target_include_directories(${EXAMPLE_LIB} PRIVATE
        ${APP_PATH}/src/duckyclaw
        ${APP_PATH}/src/duckyclaw/agent
        ${APP_PATH}/src/duckyclaw/bus
        ${APP_PATH}/src/duckyclaw/tools
        ${APP_PATH}/src/duckyclaw/memory
        ${APP_PATH}/src/duckyclaw/skills
        ${APP_PATH}/src/duckyclaw/cron_service
    )
endif()
```

---

## 7. 第六步：添加 Kconfig 选项

### 7.1 your_chat_bot 的 Kconfig

**文件**: `TuyaOpen/apps/tuya.ai/your_chat_bot/Kconfig`

完整修改后的文件内容：

```
menu "configure app (your_chat_bot) "
    config APP_CONFIG
        bool, default y
        select ENABLE_COMP_AI_DISPLAY
        select ENABLE_AI_CHAT_CUSTOM_UI

    config ENABLE_DUCKYCLAW_AGENT
        bool "Enable DuckyClaw Agent Engine"
        default n
        help
            Integrates DuckyClaw's autonomous agent loop into your_chat_bot.
            Enables: agent loop, context builder, sys_bus, tools, memory,
            skills, cron service, and voice bridge.
            When disabled, your_chat_bot runs in original voice-chat-only mode.

    config DUCKY_CLAW_AGENT_STACK
        int "Agent loop thread stack size (bytes)"
        default 24576
        depends on ENABLE_DUCKYCLAW_AGENT

    config DUCKY_CLAW_CONTEXT_BUF_SIZE
        int "Agent context buffer size (bytes)"
        default 32768
        depends on ENABLE_DUCKYCLAW_AGENT

    config DUCKY_CLAW_HISTORY_MAX_COUNT
        int "Max history message count"
        default 10
        depends on ENABLE_DUCKYCLAW_AGENT

    config SYS_BUS_OUTBOUND_STACK_SIZE
        int "Sys bus outbound dispatch stack size (bytes)"
        default 8192
        depends on ENABLE_DUCKYCLAW_AGENT

    config CRON_THREAD_STACK
        int "Cron service thread stack size (bytes)"
        default 6144
        depends on ENABLE_DUCKYCLAW_AGENT

    config TUYA_PRODUCT_ID
        string, default "tc4npvmouw5nggae"

    config ENABLE_BATTERY
        bool, default n

    rsource "../ai_components/Kconfig"
endmenu
```

---

## 8. 分阶段执行顺序

### 阶段 A：最小可运行集成（只编译通过）

**目标**：CMake 编译通过，所有符号可解析

| 步骤 | 操作 | 验证 |
|------|------|------|
| A1 | 创建 `src/duckyclaw/` 目录及所有子目录 | `ls` 检查 |
| A2 | 创建 `duckyclaw_config.h` | — |
| A3 | 复制 `sys_bus.c/h` 到 `bus/`，修改 channel 宏，添加 `SYS_CHAN_VOICE` | — |
| A4 | 复制 `agent_loop.c/h` 到 `agent/`，修改 include 路径和 `agent_send_to_user` 宏 | — |
| A5 | 复制 `context_builder.c/h` 到 `agent/`，修改 include 路径和系统提示词 | — |
| A6 | 复制 `tool_files.c/h`, `tools_register.c/h`, `tool_cron.c/h` 到 `tools/`，裁剪注册列表 | — |
| A7 | 复制 `memory_manager.c/h` 到 `memory/` | — |
| A8 | 复制 `skill_loader.c/h` 到 `skills/` | — |
| A9 | 复制 `cron_service.c/h` 到 `cron_service/` | — |
| A10 | 创建 `voice_bridge.c/h` 到 `agent/` | — |
| A11 | 创建 `duckyclaw_chat.c/h` 到 `duckyclaw/` | — |
| A12 | 修改 `CMakeLists.txt` 加入所有源文件和 include 路径 | — |
| A13 | 修改 `Kconfig` 加入 `ENABLE_DUCKYCLAW_AGENT` 及相关配置项 | — |
| A14 | 在 config 目录选择目标板的 `.config` 中添加 `CONFIG_ENABLE_DUCKYCLAW_AGENT=y` | `tos.py build` 编译成功 |

### 阶段 B：系统初始化链（能启动不崩溃）

**目标**：设备启动 → DuckyClaw 模块初始化 → 打印 free heap → 不崩溃

| 步骤 | 操作 | 验证 |
|------|------|------|
| B1 | 修改 `app_chat_bot.c` 的 include 块 | 编译通过 |
| B2 | 修改 `app_chat_bot_init()` 加入 DuckyClaw 初始化链 | 编译通过 |
| B3 | 确认 `duckyclaw_chat_init()` 中的 ASR 桥接逻辑到位 | 代码 review |
| B4 | 烧录到 T5AI，串口观察启动日志 | `PR_INFO("Free heap size:%d")` > 100 KB |
| B5 | 确认 agent loop 线程启动 | 串口看到 `"Agent loop task started"` |
| B6 | 确认各模块 init 日志 | memory_manager, skill_loader, cron_service 无报错 |
| B7 | 观察 10 分钟稳定性 | free heap log 稳定，无 crash，无 watchdog 复位 |

### 阶段 C：语音桥接功能联调

**目标**：说一句话 → ASR → Agent → TTS 回复

| 步骤 | 操作 | 验证 |
|------|------|------|
| C1 | 确认 ASR_OK 事件在 duckyclaw_chat 回调中被正确路由到 voice_bridge | 串口日志 `"voice_bridge: pushed ASR text"` |
| C2 | 确认 agent loop 收到消息并发送到云 AI | 串口日志 `"AGENT TURN START channel=voice"` |
| C3 | 说出 "你好" | Agent 回复 → LCD 显示 + TTS 播放 |
| C4 | 说出 "现在几点了" | Agent 调用工具 → 准确回复 → TTS |
| C5 | 连续交互 10 轮 | free heap 不持续下降（无泄漏） |

### 阶段 D：优化与裁剪

| 步骤 | 操作 |
|------|------|
| D1 | 根据 free heap 调整 buffer 大小（32KB → 24KB → 16KB 逐步测试） |
| D2 | 如不需要 cron，在 Kconfig 中禁用 `cron_service` |
| D3 | 如不需要 skills，在 Kconfig 中禁用 `skill_loader` |
| D4 | 调整 `DUCKY_CLAW_HISTORY_MAX_COUNT` 从 10 → 5 减少 cJSON 碎片 |
| D5 | 开启 `tal_thread_dump_watermark()` 查看各线程实际栈使用 |
| D6 | 根据 watermark 调小各栈尺寸（agent 24KB → 16KB 等） |

---

## 9. 风险与注意事项

### 9.1 编译风险

| 风险 | 缓解措施 |
|------|---------|
| `#include` 路径冲突（duckyclaw 内有和 ai_components 同名的头文件） | 所有 duckyclaw 内部引用使用 `duckyclaw/` 前缀的相对路径 |
| `claw_malloc` 宏未定义 | `duckyclaw_config.h` 必须 `#include "app_base_config.h"` |
| `SYS_CHAN_*` 宏重复定义 | 只在 `bus/sys_bus.h` 中定义一次，其他地方 include 它 |
| `ai_chat_init()` 被调用两次 | DuckyClaw 启用时由 `duckyclaw_chat_init()` 调用，原始路径跳过 |

### 9.2 运行时风险

| 风险 | 症状 | 缓解措施 |
|------|------|---------|
| 内部 SRAM 不足 | 启动时 malloc 返回 NULL，crash | 减小 `DUCKY_CLAW_CONTEXT_BUF_SIZE` 到 16KB |
| PSRAM 碎片 | 运行数小时后 malloc 失败 | 减少 cJSON 分配频率：调小 `DUCKY_CLAW_HISTORY_MAX_COUNT` |
| ASR 文字被截断 | 长语音识别结果丢失后半部分 | `voice_bridge_push_asr()` 受栈上临时 buffer 大小限制（无问题，ASR 通常 < 512 字节） |
| TTS 和 LCD 不匹配 | TTS 被 Tuya Cloud NLG 改写 | 可接受 — LCD 显示原文，TTS 意思相近即可 |
| Agent 循环阻塞 | ASR 后无回复 | 检查 semaphore 是否 post，超时 120s 后有日志 |

### 9.3 内存监控代码

在 `duckyclaw_chat.c` 或 `app_chat_bot.c` 中保留已有的堆监控定时器（`__printf_free_heap_tm_cb`），每 10 秒打印：

```c
PR_INFO("Free heap:%d, Free psram:%d",
        tal_system_get_free_heap_size(),
        tal_psram_get_free_heap_size());
```

---

## 10. 文件清单总结

### 新建文件 (7 个)

| # | 文件 | 行数估计 |
|---|------|---------|
| 1 | `src/duckyclaw/duckyclaw_config.h` | ~80 |
| 2 | `src/duckyclaw/agent/voice_bridge.h` | ~40 |
| 3 | `src/duckyclaw/agent/voice_bridge.c` | ~70 |
| 4 | `src/duckyclaw/duckyclaw_chat.h` | ~40 |
| 5 | `src/duckyclaw/duckyclaw_chat.c` | ~180 |
| 6 | `src/duckyclaw/bus/sys_bus.h` | ~60（含 SYS_CHAN_VOICE） |
| 7 | `src/duckyclaw/bus/sys_bus.c` | ~200 |

### 复制+修改的文件 (12 个)

| # | 目标文件 | 源文件 | 主要修改 |
|---|---------|--------|---------|
| 8 | `src/duckyclaw/agent/agent_loop.h` | `agent/agent_loop.h` | 无需修改 |
| 9 | `src/duckyclaw/agent/agent_loop.c` | `agent/agent_loop.c` | 替换 app_im_send → duckyclaw_chat_send_response |
| 10 | `src/duckyclaw/agent/context_builder.h` | `agent/context_builder.h` | 无需修改 |
| 11 | `src/duckyclaw/agent/context_builder.c` | `agent/context_builder.c` | 修改系统提示词为语音模式 |
| 12 | `src/duckyclaw/tools/tool_files.h` | `tools/tool_files.h` | 调整 include 路径 |
| 13 | `src/duckyclaw/tools/tool_files.c` | `tools/tool_files.c` | 调整 include 路径 |
| 14 | `src/duckyclaw/tools/tools_register.h` | `tools/tools_register.h` | 调整 include 路径 |
| 15 | `src/duckyclaw/tools/tools_register.c` | `tools/tools_register.c` | 裁剪工具注册列表 |
| 16 | `src/duckyclaw/tools/tool_cron.h` | `tools/tool_cron.h` | 调整 include 路径 |
| 17 | `src/duckyclaw/tools/tool_cron.c` | `tools/tool_cron.c` | 调整 include 路径 |
| 18 | `src/duckyclaw/memory/memory_manager.h` | `memory/memory_manager.h` | 调整 include 路径 |
| 19 | `src/duckyclaw/memory/memory_manager.c` | `memory/memory_manager.c` | 调整 include 路径 |

### 修改的现有文件 (3 个)

| # | 文件 | 修改内容 |
|---|------|---------|
| 20 | `src/app_chat_bot.c` | 添加 include + 初始化链分支 + ASR 桥接逻辑 |
| 21 | `CMakeLists.txt` | 添加 DuckyClaw 源文件和 include 路径（条件编译） |
| 22 | `Kconfig` | 添加 ENABLE_DUCKYCLAW_AGENT 及相关配置项 |

---

## 11. 验证清单

### 编译验证
- [ ] `CONFIG_ENABLE_DUCKYCLAW_AGENT=n` 时，your_chat_bot 原始功能正常编译，行为不变
- [ ] `CONFIG_ENABLE_DUCKYCLAW_AGENT=y` 时，所有新增文件编译通过，0 warning
- [ ] 链接成功，生成的 ELF/BIN 大小合理（Flash 预计增加 50-100 KB）

### 启动验证
- [ ] 串口日志依次显示: `sys_bus_init` → `voice_bridge_init` → `duckyclaw_chat_init` → `tool_registry_init` → `memory_manager_init` → `skill_loader_init` → `cron_service_init` → `agent_loop_init`
- [ ] `Free heap size` > 100 KB（内部 SRAM）
- [ ] `Free psram heap size` > 1 MB
- [ ] Agent loop thread 启动: `"Agent loop task started"`

### 功能验证
- [ ] 说 "你好" → LCD 显示用户文字 → Agent 回复 → TTS 播报 + LCD 显示回复
- [ ] 说 "现在几点了" → Agent 调用工具 → 回复当前时间 → TTS
- [ ] 说 "帮我设一个5分钟后的提醒" → Agent 调用 cron_add → 5 分钟后 cron 触发 → 提醒播报
- [ ] 连续 10 轮对话后，free heap 不持续下降（无内存泄漏）

### 稳定性验证
- [ ] 运行 1 小时，无 crash，无 watchdog 复位
- [ ] WiFi 断开重连后 agent 恢复（MQTT_CONNECTED 事件重新触发）
- [ ] Tuya Cloud MQTT 断开重连后 agent 恢复

### 内存验证（关键！）
- [ ] 启动时内部 SRAM free > 100KB
- [ ] 10 轮对话后内部 SRAM free ≥ 启动时的 80%
- [ ] PSRAM free ≥ 启动时的 90%
- [ ] `tal_thread_dump_watermark()` 显示各栈实际使用不超过分配量的 70%
