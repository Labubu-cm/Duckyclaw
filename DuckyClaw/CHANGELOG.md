# Changelog

All notable changes to DuckyClaw are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [1.2.0-dev] — 2026-07-11

### Added
- **docs/skills/** — 7 new skill documents for LLM consumption: cron, file, exec, hardware, smart_home, sensor, weather (covers all 10 MCP tools now)
- `VERSION` file — semver tracking for the project

### Changed
- **Bundle A** — Seed files (SOUL.md, USER.md, MEMORY.md, smart-home.md) rewritten for fuzzy-semantics → confirm → execute workflow
- **context_builder.c** — Enhanced prompt Rules: fuzzy semantics query-before-act, scene multi-step enforcement, cron reminder routing

### Fixed
- **B-06 (agent_loop.c)** — Removed premature `notify_turn_done()` that broke multi-tool scene chains (e.g. "晚安"→4 devices)
- **B-04 (context_builder.c)** — Daily note path corrected from `/memory/daily/YYYY-MM-DD.md` to `/memory/YYYY-MM-DD.md`
- **B-05 (duckyclaw_seed.c)** — HTML comments in seed no longer leak into LLM prompt
- **B-07 (duckyclaw_config.h)** — Removed wrong `CLAW_MEMORY_DIR` override
- **B-08 (duckyclaw_chat.c)** — Cron routing now correctly skips `IM_CHAN_OFF`
- **B-09 (tool_smart_home.c)** — Added NULL checks for device/action fields
- **B-10 (duckyclaw_seed.c)** — Added missing `#include <stdbool.h>`

## [1.1.0] — 2026-04-21

### Added
- **Dual 360° servo ears** — Physical expression interaction via `tools/tool_servo_ears.c`
- **XTEINK X4 BSP** — Board support package + LVGL demo integration
- **QQ Bot channel** — New IM channel: WebSocket Gateway v2 + REST API
- **DshanPi A1 board config**
- **KV-backed gateway config** — Runtime-overridable gateway host, port, token via `app_config_kv.h`

### Changed
- **Refactored agent loop** — Improved tool state management and logging
- **Sys bus + IM bridge** — Thread-safe mutex, configurable stack sizes, improved message posting timeout
- **Feishu bot** — Simplified to plain-text only sending, removed mention handling for API compatibility
- **CLI** — Unified CLI command handler (`app_cli_cmd.c`)
- **Message bus** — Removed mention handling from send path, simplified API

### Fixed
- **Release workflow** — GitHub + Gitee release sync
- **WebSocket auth** — Token validation during handshake

## [1.0.0] — 2026-04-13

### Added
- **DuckyClaw project init** — Forked from OpenClaw C reference, renamed to DuckyClaw
- **Agent loop** — Claw-style outer+inner loop: message_bus → AI → tools (up to 10 iterations)
- **Context builder** — Dynamic system prompt assembly (tools, SOUL, USER, MEMORY, skills, conversation history)
- **MCP Tools:**
  - `tool_cron.c` — cron_add/list/remove + get_current_time
  - `tool_files.c` — read_file/write_file/edit_file/list_dir/find_path
  - `tool_exec.c` — shell_exec, shell_get_system_info, shell_list_devices, shell_handle_command (Linux only)
  - `tool_hw.c` — gpio_write/read, i2c_scan, adc_read, uart_write/read, pwm_set, servo_set
  - `tool_lua.c` — Lua 5.4 sandbox runner
  - `tool_smart_home.c` — smart_home_control/status (5 simulated devices)
  - `tool_openclaw_ctrl.c` — OpenClaw gateway control via ACP
- **IM Component** (`IM/`): 5 channels — Telegram, Discord, Feishu, WeChat iLink, QQ Bot
  - `message_bus` — Thread-safe inbound/outbound message queue
  - `http_proxy` — TLS HTTP client
  - `ca_bundle_mini` — Built-in CA bundle (ISRG Root X1 etc.)
- **Memory system** — `memory_manager.c` (MEMORY.md + daily notes + SOUL.md + USER.md) + `session_manager.c`
- **Gateway** — `ws_server.c` (WebSocket) + `acp_client.c` (ACP protocol)
- **Heartbeat** — `heartbeat.c` device keep-alive
- **Cron service** — `cron_service.c` background scheduler (separate from MCP cron tool)
- **Lua runtime** — Full Lua 5.4 sandbox: GPIO + delay modules
- **AI Components** (`ai_components/`): agent, audio (ASR/TTS), MCP server, modes (wakeup/free/hold/oneshot), picture, skills (emotion/music), video, UI (chatbot/wechat/OLED)
- **18 board configs** covering T5AI (8), ESP32-S3 (6), Raspberry Pi, DshanPi A1, Waveshare AMOLED
- **CI/CD** — GitHub Actions: check-build + release + Gitee sync
- **Display** — LVGL chatbot + WeChat-style themes, emoji set (32px/64px), battery/WiFi status

[1.2.0-dev]: https://github.com/tuya/DuckyClaw/compare/v1.1.0...HEAD
[1.1.0]: https://github.com/tuya/DuckyClaw/compare/v1.0.0...v1.1.0
[1.0.0]: https://github.com/tuya/DuckyClaw/releases/tag/v1.0.0
