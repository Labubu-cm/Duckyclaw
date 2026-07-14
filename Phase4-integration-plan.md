# 整合 Phase 4 功能 — read_sensor + get_weather + 强化种子 & Prompt

> 基于 `docs/smart-home-test-report.md` v2.3 验收清单
> 计划日期：2026-07-14

---

## Context

`your_chat_bot` 目前有**两份副本**位于 `TuyaOpen/` 子模块内：

| 位置 | 状态 | 说明 |
|------|------|------|
| `TuyaOpen/your_chat_bot/`（顶层） | ❌ **缺 Phase 4** | 种子/prompt/工具注册都落后 |
| `TuyaOpen/apps/tuya.ai/your_chat_bot/`（apps） | ✅ **已完整集成** | `build.sh` 实际构建的版本，read_sensor/get_weather 都已集成 |

**目标**：将顶层副本更新到与 apps 副本一致，补上所有缺失功能。

测试报告 §11 说 Phase 4 "全部完成"（read_sensor、get_weather、组合场景 prompt），但顶层副本并未包含这些改动。两份副本已不同步。

---

## 改动文件清单（共 5 个文件）

所有文件均在 `D:\Tuya\DuckyClaw\TuyaOpen\your_chat_bot\` 下。参考实现在 `apps/tuya.ai/your_chat_bot/` 的同路径文件中。

---

### 1. `CMakeLists.txt` — 添加 sensor/weather 源文件

**位置**：DuckyClaw Agent 源文件列表内（`if(CONFIG_ENABLE_DUCKYCLAW_AGENT STREQUAL "y")` 块，约第 62-84 行）

**改动**：在 `tool_cron.c` 之后添加两行：
```cmake
${DUCKYCLAW_PROJECT_ROOT}/tools/tool_sensor.c
${DUCKYCLAW_PROJECT_ROOT}/tools/tool_weather.c
```

**参考**：apps 副本 `CMakeLists.txt` 第 68-69 行

---

### 2. `src/duckyclaw/tools/tools_register.c` — 注册 sensor 和 weather 工具

**改动**：
1. `#include` 区添加两行：
   ```c
   #include "tool_sensor.h"
   #include "tool_weather.h"
   ```
2. `__ai_mcp_init()` 函数中，`tool_smart_home_register()` 之后添加：
   ```c
   TUYA_CALL_ERR_LOG(tool_sensor_register());
   TUYA_CALL_ERR_LOG(tool_weather_register());
   ```
3. 更新 PR_INFO 日志字符串为：
   ```
   "DuckyHome MCP tools registered (files, cron, smart_home, sensor, weather)"
   ```

**参考**：apps 副本 `tools_register.c` 第 12-13、39-40、42 行

---

### 3. `src/tuya_main.c` — 连接 weather_update_cache

**位置**：`__weather_fetch()` 函数内，`tuya_weather_get_current_conditions(&cond)` 成功后

**改动**：
1. 文件顶部添加 `#include "tool_weather.h"`
2. 在 `if (OPRT_OK == tuya_weather_get_current_conditions(&cond)) {` 之后添加：
   ```c
   weather_update_cache(&cond);
   ```

**原理**：MCP `get_weather` 工具依赖 `weather_update_cache()` 写入的缓存数据。当前代码只把天气发给 LCD 显示，没有喂给 MCP 工具缓存。30 分钟定时器和 NTP 同步回调都经过 `__weather_fetch()`，加这一个点全覆盖。

**参考**：apps 副本 `tuya_main.c` 第 244 行

---

### 4. `src/duckyclaw/duckyclaw_seed.c` — 升级种子文件内容

四个种子文件全部替换为 Bundle A 增强版本（参考 apps 副本 `duckyclaw_seed.c` 全文）：

| 文件 | 当前（基础版） | 目标（增强版） |
|------|---------------|---------------|
| **SOUL.md** | 简单身份描述 | + Behavior Rules（Command Handling / 模糊语义 / 场景 / Light Preferences / Cron / 中文Tone） |
| **USER.md** | 简单房间列表 | + 作息时间表（07:30/13:00/23:30/00:30）+ 中英对照设备映射表（含引脚号） |
| **MEMORY.md** | 空占位符 | + Preferences（3 色）+ Schedule（4 项）+ LLM 更新指引 |
| **smart-home.md** | 简单设备列表 + 简表场景 | + Device Mapping 中英对照表 + 编号步骤场景 + "MUST execute ALL steps" 警告 |

---

### 5. `src/duckyclaw/agent/context_builder.c` — 增强 Prompt

`context_build_system_prompt()` 函数内多处改动：

| 改动 | 说明 |
|------|------|
| **5a. 首段 Identity** | 改为具体硬件描述 "ATK T5AI Mini board, 2.4\" LCD" |
| **5b. 规则标题 + 模糊语义** | "CRITICAL RULES" → "Tool Execution Rules"；新增明确指令直接执行 vs 模糊语义先确认 |
| **5c. 新增 Sensors & Weather 区块** | 描述 read_sensor（SHT31 室内温湿度）和 get_weather（云端天气）的使用场景和触发词 |
| **5d. Memory Rules 第 5 条** | 模糊意图处理指引 |
| **5e. Scene Modes 标题加警告** | "CRITICAL: call ALL listed devices, do NOT stop early" |
| **5f. 移除 SOUL/USER 文件注入** | Personality 和 User Info 由 Tuya Cloud Agent prompt 管理 |

---

## 实施顺序

| 步骤 | 文件 | 原因 |
|------|------|------|
| 1 | `CMakeLists.txt` | 编译基础设施，必须先加否则找不到符号 |
| 2 | `tools_register.c` | 注册 MCP 工具 |
| 3 | `tuya_main.c` | 运行时数据通路 |
| 4 | `duckyclaw_seed.c` | 种子文件内容升级 |
| 5 | `context_builder.c` | Prompt 增强 |

每步修改后均可单独编译验证，无阻塞依赖。

---

## 验证 Checklist

编译后烧录到 ATK T5AI Mini 板，依次验证：

1. **编译通过** — Flash 占用 < 90%，0 errors
2. **启动串口日志**出现：
   - `seed wrote: /config/SOUL.md`（四个种子文件各一条）
   - `DuckyHome MCP tools registered (files, cron, smart_home, sensor, weather)`
3. **飞书或串口发送 `read /config/SOUL.md`** — 返回含 Behavior Rules 的完整内容
4. **飞书发送 `今天天气怎么样`** — 触发 `get_weather` 工具，返回天气描述
5. **飞书发送 `热不热`** — 触发 `read_sensor` 工具，返回温湿度
6. **飞书发送 `打开客厅灯`** — 直接执行（明确指令路径回归）
7. **飞书发送 `我回来了`** — 三步场景全部执行（B-06 修复验证）
8. **飞书发送 `1分钟后开窗帘`** — cron 定时触发 + 舵机动 + 无 TTS

---

## 参考文件清单

| 用途 | 路径（apps 副本，做对比时看这些） |
|------|----------------------------------|
| CMakeLists 参考 | `TuyaOpen/apps/tuya.ai/your_chat_bot/CMakeLists.txt` |
| tools_register 参考 | `TuyaOpen/apps/tuya.ai/your_chat_bot/src/duckyclaw/tools/tools_register.c` |
| tuya_main 参考 | `TuyaOpen/apps/tuya.ai/your_chat_bot/src/tuya_main.c` |
| seed 参考 | `TuyaOpen/apps/tuya.ai/your_chat_bot/src/duckyclaw/duckyclaw_seed.c` |
| context 参考 | `TuyaOpen/apps/tuya.ai/your_chat_bot/src/duckyclaw/agent/context_builder.c` |
| 测试报告 | `docs/smart-home-test-report.md` |
