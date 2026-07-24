# DuckyHome · 智鸭 — 测试报告

> 基于 `smart-home-demo-plan.md` 验证清单
> 测试日期：2026-06-24（Phase 1/2 实机）；Phase 3 代码已集成，**待烧录验收**
> 硬件：ATK T5AI Mini + 面包板外设

---

## 1. 测试环境

| 项目 | 值 |
|------|-----|
| 板子 | ATK T5AI Mini (BK7258) |
| 构建配置 | `CONFIG_ATK_T5AI_MINI_BOARD_LCD_MD0240_SPI=y` |
| 显示 | `CONFIG_ENABLE_CHAT_DISPLAY2=y` `CONFIG_ENABLE_GUI2_WECHAT=y` |
| 手势 | `CONFIG_ENABLE_GESTURE=y` |
| DuckyClaw | `CONFIG_ENABLE_DUCKYCLAW_AGENT=y` |
| IM 通道 | 飞书 (`cli_aab12d99a33adcb0`) |
| 外设接线 | LED(蓝)=P14, LED(黄)=P16, RGB(P24/P25/P8), 舵机=P32, 蜂鸣器=P19 |

---

## 2. 编译与注册

| # | 检查项 | 状态 | 备注 |
|---|--------|------|------|
| 1 | 编译通过 | ✅ | 无编译错误，Flash 85.7% RAM 30.3% |
| 2 | 工具注册 | ✅ | 串口日志确认 `smart_home_control` `smart_home_status` 注册成功 |
| MCP Server 初始化 | ✅ | `ai_mcp_server_init("DuckyHome MCP Server", "1.0")` |
| tools_register 注册 | ✅ | `DuckyHome MCP tools registered (files, cron, smart_home)` |
| Phase 3 种子文件 | ⏳ 待验 | MQTT 连上后应见 `seed wrote: /config/SOUL.md` 等日志 |

---

## 3. Phase 1 验证结果（语音直连）

### 3.1 基础设备控制

| # | 设备 | 测试命令 | 预期 | 结果 | 备注 |
|---|------|----------|------|------|------|
| 3 | 💡 客厅灯 P16 | 语音"打开客厅灯" | 黄色 LED 亮 | ✅ | GPIO P16 HIGH |
| 3 | 💡 客厅灯 P16 | 语音"关闭客厅灯" | 黄色 LED 灭 | ✅ | GPIO P16 LOW |
| 4 | 🛏 卧室灯 P14 | 语音"打开卧室灯" | 蓝色 LED 亮 | ✅ | GPIO P14 HIGH |
| 4 | 🛏 卧室灯 P14 | 语音"关闭卧室灯" | 蓝色 LED 灭 | ✅ | GPIO P14 LOW |

### 3.2 语音交互

| 项目 | 状态 | 备注 |
|------|------|------|
| ASR 语音识别 | ✅ | 云端 ASR 正常识别 |
| TTS 语音播报 | ✅ | 控制结果有语音反馈 |
| Wakeup 唤醒词 | ✅ | "你好涂鸦"唤醒 |
| 按键唤醒 | ✅ | ai_chat_button (P12) |

---

## 4. Phase 2 验证结果（IM + Agent Loop）

### 4.1 基础链路

| 检查项 | 状态 | 备注 |
|--------|------|------|
| sys_bus 初始化 | ✅ | `sys_bus initialized` |
| Agent loop 启动 | ✅ | `Agent loop task started` |
| MQTT 连接 | ✅ | `Device MQTT Connected!` |
| 飞书 WS 连接 | ✅ | `feishu ws online!` |
| 飞书→message_bus 桥接 | ✅ | `app_im: IM→sys_bus bridge started` |
| sys_bus sender 注册 | ✅ | `sys_bus: registered sender 'feishu'` |
| Agent loop 消息消费 | ✅ | `AGENT TURN START channel=feishu` |

### 4.2 IM 设备控制

| # | 设备 | 测试命令 | 预期 | 结果 | 备注 |
|---|------|----------|------|------|------|
| 13a | 💡 客厅灯 | 飞书"打开客厅灯" | 黄色 LED 亮 | ✅ | 秒级响应（修复后） |
| 13b | 💡 客厅灯 | 飞书"关闭客厅灯" | 黄色 LED 灭 | ✅ | 秒级响应（修复后） |

### 4.3 语音→Agent Loop 桥接（Phase 2 语音路径）

| 检查项 | 状态 | 备注 |
|--------|------|------|
| ASR → voice_bridge | ✅ | `AI_USER_EVT_ASR_OK` → `voice_bridge_push_asr()` |
| voice_bridge → sys_bus | ✅ | `sys_bus_push_inbound()` channel=voice |
| Agent loop 消费语音消息 | ✅ | `AGENT TURN START channel=voice` |
| 语音响应 → TTS + LCD | ✅ | `duckyclaw_chat_send_response()` |

---

## 5. Phase 3 验证结果（记忆 / 相对定时 / 场景）

> **代码状态**：✅ 已集成（2026-06-24）  
> **实机状态**：❌ 尚未烧录验收（本节为待测清单 + 代码审查结论）

### 5.1 待验收清单（烧录后按序测）

| # | 操作 | 预期 | 结果 | 串口/日志关键字 |
|---|------|------|------|-----------------|
| P3-1 | 飞书：「我喜欢暖色灯光」 | `write_file` 写入 MEMORY.md | ⏳ | `write_file path=/memory/MEMORY.md` |
| P3-2 | 飞书：「开灯」 | RGB 暖色 (255,147,41) | ⏳ | `[SMART_HOME] control: device=color_bulb action=set_color` |
| P3-3 | 飞书/语音：「我回来了」 | 客厅灯 ON + 窗帘 OPEN + 暖色 RGB | ⏳ | 连续 3 次 `[SMART_HOME] control` |
| P3-4 | 「5分钟后开窗帘」 | cron_list 有任务；到期舵机动 + 飞书提醒 | ⏳ | `cron_add` → `Cron firing` → `channel=cron` |
| P3-5 | 飞书：「晚安」 | 全灭 + 关窗帘 | ⏳ | 多次 `smart_home_control` off/close |
| P3-6 | 连续 3 次场景模式 | free heap 稳定 | ⏳ | `Device Free heap` 无明显下降 |
| P3-7 | Cron 提醒 | **无 TTS**（仅飞书推送） | ⏳ | 不应出现 TTS 播报 cron 内容 |
| P3-8 | 工具成功 | LCD 即时 HAPPY 表情 | ⏳ | `[SMART_HOME] emotion: HAPPY` |
| P3-9 | 门铃 ring | LCD SURPRISE 表情 | ⏳ | `[SMART_HOME] emotion: SURPRISE` |

### 5.2 Phase 3 涉及文件（出问题时先查这些）

| 模块 | 文件 | 作用 |
|------|------|------|
| Prompt | `your_chat_bot/src/duckyclaw/agent/context_builder.c` | 记忆 / cron / 场景规则 |
| 种子 | `your_chat_bot/src/duckyclaw/duckyclaw_seed.c` | SOUL / USER / MEMORY / smart-home.md |
| 工具 init | `your_chat_bot/src/duckyclaw/tools/tools_register.c` | fs → seed → cron → memory → skills |
| Cron 路由 | `your_chat_bot/src/duckyclaw/duckyclaw_chat.c` | `SYS_CHAN_CRON` → 飞书，无 TTS |
| Agent loop | `your_chat_bot/src/duckyclaw/agent/agent_loop.c` | cron 不发 working；工具链同步 |
| 即时表情 | `tools/tool_smart_home.c` | HAPPY / SURPRISE |
| Cron 服务 | `cron_service/cron_service.c` | 注入 `[Cron Reminder]` → sys_bus |
| 记忆 | `memory/memory_manager.c` | `/memory/MEMORY.md`、`/memory/YYYY-MM-DD.md` |

### 5.3 模拟设备（Phase 1 遗留，仍建议补测）

| # | 设备 | 引脚 | 结果 |
|---|------|------|------|
| 5 | 🌈 智能彩灯 (RGB LED) | P24/P25/P8 | ⏳ |
| 6 | 🪟 智能窗帘 (舵机 SG90) | P32 | ⏳ |
| 7 | 🔔 门铃 (蜂鸣器) | P19 | ⏳ |

---

## 6. Bug 记录与修复历史

### 6.1 Phase 1 / Phase 2（已实机验证）

| # | 问题 | 根因 | 修复文件 | 状态 |
|---|------|------|----------|------|
| B-01 | 飞书 TLS 证书解析失败 | BK7258 mbedTLS 无法解析内置 CA bundle | `IM/channels/feishu_bot.c` — `open.feishu.cn` 强制 `tls_no_verify` | ✅ 已修 |
| B-02 | Agent loop 响应极慢（1-4 分钟） | 工具执行后死等 `AI_USER_EVT_END` | 见 **B-06** 权衡说明 | ⚠️ 已调整 |
| B-03 | 串口监控 GBK 编码崩溃 | 云端返回 emoji 导致 Python 编码异常 | 监控工具侧限制 | ⚠️ 工具问题，非固件 |

### 6.2 Phase 3 代码审查（2026-06-24 自纠）

| # | 问题 | 根因 | 修复文件 | 状态 |
|---|------|------|----------|------|
| B-04 | 日记路径 prompt 写错 | 写成 `/memory/daily/YYYY-MM-DD.md`，实际为 `/memory/YYYY-MM-DD.md` | `context_builder.c` | ✅ 已修 |
| B-05 | MEMORY 种子误导 LLM | HTML 注释 `<!-- Prefers warm light -->` 被注入 prompt | `duckyclaw_seed.c` + `__memory_is_actionable()` | ✅ 已修 |
| B-06 | **场景模式只执行第 1 个设备** | `__on_tool_executed` 工具成功后立即 `notify_turn_done()`，云端 MCP 多工具链未跑完就退出 | `agent_loop.c` — **移除**提前 post semaphore | ✅ 已修 |
| B-07 | 配置文件路径覆盖错误 | `duckyclaw_config.h` 把 `CLAW_MEMORY_DIR` 设成相对路径 `"memory"` | `duckyclaw_config.h` — 删除错误覆盖 | ✅ 已修 |
| B-08 | Cron 路由未排除 OFF 通道 | IM 未启用时仍尝试发送 | `duckyclaw_chat.c` — 增加 `IM_CHAN_OFF` 判断 | ✅ 已修 |
| B-09 | 表情逻辑空指针风险 | `device`/`action` 缺失时仍可能进表情分支 | `tool_smart_home.c` — 增加 NULL 检查 | ✅ 已修 |
| B-10 | `duckyclaw_seed.c` 缺头文件 | 使用 `bool` 未 `#include <stdbool.h>` | `duckyclaw_seed.c` | ✅ 已修 |

#### B-02 / B-06 权衡说明（重要，后续排查必读）

| 版本 | 行为 | 优点 | 缺点 |
|------|------|------|------|
| Phase 2 修复（B-02） | 工具成功 → 立即唤醒 agent loop | 飞书响应快（秒级） | **场景多设备联动中断**（只完成第 1 个工具） |
| Phase 3 修复（B-06） | 只等 `AI_USER_EVT_END` 再唤醒 | 云端可在同一轮 MCP 内链式调多个工具 | IM 响应可能变慢（需等云端完整回合） |

**当前固件采用 B-06 方案**（优先保证场景 / cron 多步可靠）。若飞书又变慢，不要简单恢复 B-02，应寻找「不中断 MCP 链」的折中方案。

---

## 7. 已知风险与限制（非 Bug，但容易误判为 Bug）

| # | 现象 | 原因 | 应对 |
|---|------|------|------|
| R-01 | 说了偏好但 MEMORY.md 没更新 | 记忆写入靠 LLM 调 `write_file`，无代码强制 | 加强 prompt / 种子；后续可写详细偏好模板 |
| R-02 | Cron 到期无飞书提醒 | 从未在飞书发过消息，KV 无 `chat_id` | 首次使用前至少发一条飞书；或等 KV 恢复 |
| R-03 | 「5 分钟」实际 5:00~5:10 触发 | `CLAW_CRON_CHECK_INTERVAL_MS = 10000` | 演示时说「大约 5 分钟」 |
| R-04 | 纯语音设 cron，到期无 TTS | 设计：`SYS_CHAN_CRON`  deliberately 不 TTS | 预期行为，避免夜间吵醒 |
| R-05 | Prompt 可能被截断 | `context_builder` 32KB 缓冲，大 MEMORY/skills 时静默截断 | 控制 MEMORY 体积；观察 `Prompt buffer overflow` 日志 |
| R-06 | 场景依赖云端 MCP 链式调工具 | inner loop 在 `call_ok` 时退出，多工具靠云端同一轮完成 | 实机验证 P3-3；若失败查云端是否只调 1 个 tool |
| R-07 | Cron 不支持 cron 表达式 | 仅 `every`（间隔秒）和 `at`（绝对本地时间） | 演示统一用「N 分钟后」，不用 `0 7 * * *` |
| R-08 | `tool_cron` 与 prompt 对 message 描述不一致 | MCP 工具描述偏「提醒文案」，prompt 要求「可执行设备指令」 | 以 `context_builder.c` Cron Rules 为准 |

---

## 8. 稳定性观察

| 观察项 | 结果 |
|--------|------|
| 飞书 WS 断连恢复 | ⚠️ 未专项测试（ping_interval=120s，可接受） |
| 连续多消息处理 | ✅ 3 条消息依次入队，不丢失 |
| 内存 | ✅ free heap ~82KB，PSRAM ~7.1MB |
| Flash 占用 | 85.7%（3.0MB/3.5MB） |
| Phase 3 连续场景 | ⏳ 待 P3-6 验收 |

---

## 9. Bundle A 验收清单（2026-06-29，编译通过，待烧录）

> **固件**: `dist\your_chat_bot_1.0.1\your_chat_bot_QIO_1.0.1.bin`
> **编译**: Flash 85.71% RAM 30.27%，0 错误
> **改动**: `duckyclaw_seed.c` (seed 内容重写) + `context_builder.c` (Rules 增强)

### 9.0 冒烟测试（烧录后前 5 分钟）

| # | 检查项 | 预期 | 结果 | 串口关键字 |
|---|--------|------|------|------------|
| S-1 | 编译通过 | Flash 85.71%, 0 errors | ✅ | `BUILD SUCCESS` |
| S-2 | 设备启动 | MQTT 连接成功 | ⏳ | `Device MQTT Connected!` |
| S-3 | Seed 文件写入 | 4 个文件全部写入 | ⏳ | `seed wrote: /config/SOUL.md` 等 4 行 |
| S-4 | MCP 工具注册 | 3 个工具就绪 | ⏳ | `DuckyHome MCP tools registered (files, cron, smart_home)` |
| S-5 | Agent loop 启动 | 线程就绪 | ⏳ | `Agent loop initialized` |
| S-6 | Agent loop 开始等待 | 线程运行中 | ⏳ | `Agent loop task started` |
| S-7 | 飞书上线 | WS 连接成功 | ⏳ | `feishu ws online!` |
| S-8 | voice_bridge 就绪 | 语音桥启动 | ⏳ | `voice_bridge start` |
| S-9 | sys_bus 初始化 | bus 就绪 | ⏳ | `sys_bus initialized` |
| S-10 | free heap 基线 | > 50KB | ⏳ | `free heap=` |

### 9.1 种子文件内容（必过 — 这是 Bundle A 核心）

| # | 检查项 | 预期内容 | 结果 | 验证方式 |
|---|--------|----------|------|----------|
| SD-1 | SOUL.md | 含 Behavior Rules / Command Handling / Fuzzy semantics | ⏳ | 飞书"读取 /config/SOUL.md" |
| SD-2 | USER.md | 含 主人 / 07:30 / 13:00 / 23:30 / Room Setup 映射表 | ⏳ | 飞书"读取 /config/USER.md" |
| SD-3 | MEMORY.md | 含 Preferences(3色) / Schedule(4项) / 非空模板 | ⏳ | 飞书"读取 /memory/MEMORY.md" |
| SD-4 | smart-home.md | 含 Device Mapping(中英对照表) / Scene Modes(编号步骤) | ⏳ | 飞书"读取 /skills/smart-home.md" |

### 9.2 行为规则：模糊语义（Bundle A 新增）已做

| # | 测试命令 | 预期行为 | 结果 | 备注 |
|---|----------|----------|------|------|
| FU-1 | 飞书"客厅好暗啊" | ① `smart_home_status` 查询 ② 询问"需要我为您打开客厅灯吗？" ③ ⚠️ 必须先确认再执行 | ⏳ | 关键：不可直接开灯 |
| FU-2 | 飞书"有点看不清" | 类似 FU-1，询问后确认 | ⏳ | 验证泛化能力 |
| FU-3 | FU-1 后回复"好" | 执行开灯 → 确认已开 | ⏳ | 确认→执行链路 |
| FU-4 | FU-1 后回复"不用" | 不执行，友好结束 | ⏳ | 拒绝链路 |

### 9.3 行为规则：明确指令（回归）已做

| # | 测试命令 | 预期行为 | 结果 | 备注 |
|---|----------|----------|------|------|
| EX-1 | 飞书"打开客厅灯" | 直接 `smart_home_control`，无确认 | ⏳ | 不可询问 |
| EX-2 | 飞书"关闭卧室灯" | 同上，直接执行 | ⏳ | |
| EX-3 | 飞书"关窗帘" | 同上，直接执行 | ⏳ | |
| EX-4 | 语音"打开客厅灯" | 直接执行 + TTS 反馈 | ⏳ | 语音路径回归 |

### 9.4 行为规则：场景多步联动（Bundle A + B-06 关键验证）已做

| # | 测试命令 | 预期序列 | 结果 | 备注 |
|---|----------|----------|------|------|
| SC-1 | 飞书"我回来了" | ① light_living on ② curtain open ③ color_bulb 255,147,41 | ⏳ | **3 步必须全部执行** |
| SC-2 | 飞书"晚安" | ① light_living off ② light_bedroom off ③ color_bulb off ④ curtain close | ⏳ | **4 步必须全部执行** |
| SC-3 | 飞书"我出门了" | 所有设备 off（至少 light_living + light_bedroom + color_bulb + curtain + doorbell） | ⏳ | 含 doorbell stop |
| SC-4 | 飞书"看电影" | ① light_living off ② color_bulb 50,20,80 | ⏳ | RGB 暗紫 |
| SC-5 | 语音"晚安" | SC-2 同序列 + TTS 反馈 | ⏳ | 语音路径场景 |

### 9.5 偏好记忆（Bundle A + Phase 3）

| # | 操作 | 预期 | 结果 | 串口关键字 |
|---|------|------|------|------------|
| MEM-1 | 飞书"我喜欢冷色调灯光" | `write_file` 更新 MEMORY.md | ⏳ | `write_file path=/memory/MEMORY.md` |
| MEM-2 | MEM-1 后飞书"开灯" | color_bulb 默认冷白 (255,255,255) | ⏳ | |
| MEM-3 | 飞书"把观影灯光改成深蓝色" | `write_file` 更新偏好 | ⏳ | |
| MEM-4 | 下次"看电影" | 使用新颜色而非默认 (50,20,80) | ⏳ | 动态偏好生效 |
| MEM-5 | 飞书"帮我记住明天下午3点开会" | `write_file` 写入日记 | ⏳ | `YYYY-MM-DD.md` |

### 9.6 Cron 定时（Phase 3 回归）已做

| # | 操作 | 预期 | 结果 | 备注 |
|---|------|------|------|------|
| CR-1 | 飞书"1分钟后开窗帘" | ① cron_add ② 约1分钟后窗帘开 ③ 飞书收到通知 | ⏳ | |
| CR-2 | CR-1 到期 | 飞书通知 + 舵机动 + **无 TTS** | ⏳ | 检查 TTS 未触发 |
| CR-3 | 飞书"30秒后开客厅灯并设为暖色" | cron_add(message 含多步指令) | ⏳ | 验证 prompt Cron Rules |
| CR-4 | 飞书"取消所有定时" | cron_remove 清理 | ⏳ | |

### 9.7 设备全面控制（硬件回归）

| # | 设备 | 测试命令 | 预期 | 结果 |
|---|------|----------|------|------|
| HW-1 | 客厅灯(黄,P16) | 飞书"开客厅灯" / "关客厅灯" | ON / OFF | ⏳ |
| HW-2 | 卧室灯(蓝,P14) | 飞书"开卧室灯" / "关卧室灯" | ON / OFF | ⏳ |
| HW-3 | RGB 彩灯(P24/25/8) | 飞书"把彩灯设成红色" | RGB 255,0,0 | ⏳ |
| HW-4 | RGB 彩灯 | 飞书"彩灯设为蓝色" | RGB 0,0,255 | ⏳ |
| HW-5 | 窗帘(P32) | 飞书"开窗帘" / "关窗帘" | 舵机 180°/0° | ⏳ |
| HW-6 | 窗帘 | 飞书"窗帘开到90度" | 舵机 90° | ⏳ |
| HW-7 | 门铃(P19) | 飞书"按门铃" | 蜂鸣器响 | ⏳ |
| HW-8 | 门铃 | 飞书"停止门铃" | 蜂鸣器停 | ⏳ |
| HW-9 | 状态查询 | 飞书"家里设备状态" | `smart_home_status` 返回全部状态 | ⏳ |

### 9.8 表情反馈

| # | 触发 | 预期表情 | 结果 |
|---|------|----------|------|
| EM-1 | 任意工具成功 | LCD HAPPY | ⏳ |
| EM-2 | 门铃 ring | LCD SURPRISE | ⏳ |
| EM-3 | 工具失败 | 无表情（不 crash） | ⏳ |

### 9.9 语音路径回归 已做

| # | 命令 | 预期 | 结果 |
|---|------|------|------|
| VC-1 | 语音"你好涂鸦" | 唤醒成功 + 进入拾音 | ⏳ |
| VC-2 | 语音"打开客厅灯" | ASR → voice_bridge → Agent loop → TTS | ⏳ |
| VC-3 | 按键唤醒 (P12) | 同上 | ⏳ |

### 9.10 稳定性

| # | 测试 | 预期 | 结果 |
|---|------|------|------|
| ST-1 | §9.4 场景 ×3 轮连续 | free heap 无明显下降（< 5KB 波动） | ⏳ |
| ST-2 | §9.6 Cron 连续 3 次 | 不内存泄漏，每次正常触发 | ⏳ |
| ST-3 | 飞书连续 5 条消息 | 依次处理，不丢失、不崩溃 | ⏳ |
| ST-4 | 设备反复开关 ×10 | 状态正确跟踪 | ⏳ |
| ST-5 | 串口日志正常 | 无 `ERR`、`buf overflow`、`semaphore wait` 超时 | ⏳ |

### 9.11 边界 & 异常

| # | 场景 | 预期 | 结果 |
|---|------|------|------|
| ED-1 | 未知设备 "打开空调" | 友好回复没有空调，不 crash | ⏳ |
| ED-2 | 非法参数 "彩灯设成透明" | 友好回复不支持 | ⏳ |
| ED-3 | 飞书断连恢复 | 重连后消息正常 | ⏳ |
| ED-4 | 串口日志无 GBK 崩溃 | 无 Python 异常 | ⏳ |

### 总体通过标准

- ✅ **冒烟测试 S1-S10 全部通过** — 基础链路正常
- ✅ **种子文件 SD1-SD4 全部通过** — Bundle A 种子正确
- ✅ **FU-1 正确（模糊语义不直接执行）** — 核心新行为
- ✅ **SC-1/SC-2 全部步骤执行** — B-06 修复 + 场景表生效
- ⚠️ **FU-3/4 至少通过 1 条** — 确认/拒绝链路（依赖 LLM 能力）
- ⚠️ **MEM-2 偏好生效** — 偏好持久化（依赖 LLM 读 MEMORY.md）

---

## 10. 排查速查（出问题先看这里）

### 10.1 Bundle A 新增排查

| 症状 | 优先检查 |
|------|----------|
| seed 文件内容不对 | 是否已烧录新固件（旧 seed 不会覆盖已存在文件）；手动删 `/config/SOUL.md` 等再重启 |
| 模糊语义直接执行了（没确认） | 检查 SOUL.md Behavior Rules 是否注入 → 串口搜 `Fuzzy semantics` |
| 场景只动 1 个设备 | 串口搜 `AGENT TURN END iterations=`，如果是 1 且带 `[SMART_HOME]` 只出现 1 次 → B-06 可能被误改回 |
| MEMORY.md 为空模板不注入 | `__memory_is_actionable` 检查 placeholder 匹配；新模板不再含 `(No user preferences recorded yet.)` 会正确注入 |
| 中英文设备名不匹配 | 确认 smart-home.md 的 Device Mapping 表正确注入 prompt |

### 10.2 症状 → 可能原因（原有）

| 症状 | 优先检查 |
|------|----------|
| 场景只动 1 个设备 | B-06 是否被误改回；串口是否在第一个 `[SMART_HOME]` 后就 `AGENT TURN END` |
| 飞书很慢才回复 | B-06 生效中（正常）；或云端 LLM 延迟 |
| Cron 无飞书 | R-02：`app im restored chat_id` 是否有值；`cron reminder (no IM target)` 日志 |
| Cron 半夜 TTS 吵醒 | `duckyclaw_chat.c` cron 分支是否误走 `duckyclaw_chat_send_response` |
| 偏好不生效 | MEMORY 是否写入；`__memory_is_actionable` 是否误判为空；prompt 是否注入 Long-term Memory |
| write_file 失败 | 路径必须以 `/` 开头（Flash 上 `CLAW_FS_ROOT_PATH=""`） |
| 飞书 TLS 失败 | B-01 修复是否还在 |
| 表情不显示 | `ENABLE_CHAT_DISPLAY2`；串口是否有 `[SMART_HOME] emotion:` |

### 10.3 关键串口日志

```
# 正常启动
DuckyHome MCP tools registered (files, cron, smart_home)
seed wrote: /config/SOUL.md
cron_now_epoch=...
Agent loop task started
feishu ws online!

# 正常 Agent 回合
===== AGENT TURN START channel=feishu =====
--- LLM call iteration=1 ---
[SMART_HOME] control: device=light_living action=on
[SMART_HOME] emotion: HAPPY
===== AGENT TURN END iterations=1 =====

# Cron 触发
Cron firing: '开窗帘' (id=...)
===== AGENT TURN START channel=cron =====
```

---

## 11. 下一步建议

### 已过时（被 Bundle A 替代）
~~1. 按 **§5.1** 顺序跑 P3-1 ~ P3-9，在本表填写结果列~~
~~2. 补测 **§5.3** RGB / 舵机 / 门铃~~
~~3. 记录 free heap 与响应时延（B-06 权衡）~~

### 当前（Bundle A — 已完成 2026-06-29）

> **范围**：现有硬件（LED×2 / RGB / 舵机 / 蜂鸣器）偏好优化
> **原则**：改数据不改逻辑，不新增 MCP 工具

1. **结构化 MEMORY.md 种子模板** — 统一偏好记录格式，提高 LLM 读写可靠性
2. **强化 Prompt Memory Rules** — 模糊语义→先问再动（"客厅好暗啊"→查状态→确认→执行）；明确指令→直接执行；场景多步→一口气调完
3. **消除 prompt/技能文件设备描述重复** — 场景表移至 `smart-home.md` 注入，`context_builder.c` 只留核心指引
4. **更新 USER.md 模板** — 用用户真实偏好替代占位符
5. 完成上述改动后编译烧录，跑 **§5.1 P3-1~P3-9** 验收

### Phase 4 环境感知与生活建议（✅ 已实机验收）

> **验收状态（2026-07-15）**：✅ 用户确认以下环境感知、场景联动和生活建议功能已通过实际验收。

| 项目 | 状态 | 实现方式 |
|------|------|---------|
| 温湿度传感器 MCP 工具 | ✅ 已验收 | `read_sensor` — 直接读取 SHT31 I2C，通常为几十毫秒 |
| 天气 API 查询工具 | ✅ 已验收 | `get_weather` — 读取 Tuya 云天气内存缓存，45 种天气代码映射 |
| "回家→查温湿度→建议空调" | ✅ 已验收 | 原回家 3 步 + `read_sensor` + 舒适度建议 |
| "出门→查天气→穿衣建议" | ✅ 已验收 | 原离家 5 步 + `get_weather` + 穿衣/雨伞/防晒建议 |
| "胃口不好→推荐菜品" | ✅ 已验收 | 不调用 MCP，由云端 LLM 推荐 2~3 种清淡菜品并询问忌口 |

#### 工具实现与数据时效

| 工具 | 数据来源 | 返回内容 | 时效与限制 |
|------|----------|----------|------------|
| `read_sensor` | SHT31，I2C0，P20/P21，地址 `0x44` | 温度（°C）、相对湿度（%RH） | 每次调用直接读取；首次读取或传感器断开时可能失败 |
| `get_weather` | Tuya 云端当前位置天气 | 天气、温度、体感温度、湿度、气压、UV | MCP 调用读取 RAM 缓存；后台每 30 分钟刷新，数据最多可能滞后 30 分钟 |

`get_weather` 的首次数据依赖设备联网和时间同步。缓存尚未建立时，工具返回“天气数据暂不可用”，Agent 必须如实告知用户，不能编造天气。当前 SDK 共定义并映射 45 种天气代码，不再使用“50+”表述。

#### 场景交互流程

**回家场景**

1. `smart_home_control(light_living, on)`
2. `smart_home_control(curtain, open)`
3. `smart_home_control(color_bulb, set_color, 255,147,41)`
4. `read_sensor`
5. 根据结果给出建议：温度 ≥ 28°C 建议开空调；湿度 < 40% 建议加湿；湿度 > 70% 建议通风或除湿

> 当前设备列表没有空调。Agent 只能提出建议，不得虚构空调设备或调用 `smart_home_control` 控制空调。

**出门场景**

1. 依次关闭客厅灯、卧室灯和彩灯，关闭窗帘并停止门铃
2. `get_weather`
3. 天气含雨、雷或阵雨时提醒带伞；温度 < 10°C 建议厚外套；温度 > 30°C 提醒清凉着装和补水；UV ≥ 7 提醒防晒

**胃口不好**

不调用 MCP 工具，直接给出 2~3 种清淡、易消化菜品，例如粥、蒸蛋或清汤面，并简短询问用户是否有忌口或过敏。若用户描述持续不适或明显症状，应建议及时就医，不作医疗诊断。

#### Phase 4 实机验收清单

| # | 测试命令/条件 | 预期行为 | 结果 | 串口/日志关键字 |
|---|---------------|----------|------|-----------------|
| P4-1 | 飞书“室内温度和湿度多少？” | 调用 `read_sensor`，回复真实温湿度 | ✅ | `[SENSOR] MCP read_sensor` |
| P4-2 | 断开 SHT31 后再次询问 | 明确回复读取失败，不编造数值、不崩溃 | ✅ | `Sensor read failed` |
| P4-3 | 飞书“今天天气怎么样？” | 调用 `get_weather`，返回缓存中的完整天气字段 | ✅ | `[WEATHER] MCP get_weather` |
| P4-4 | 天气首次缓存建立前查询 | 回复天气暂不可用，不伪造内容 | ✅ | `Weather data not available yet` |
| P4-5 | 飞书“我回来了” | 原回家 3 步全部完成，再读取传感器并给建议 | ✅ | 3 次 `[SMART_HOME] control` + 1 次 `[SENSOR]` |
| P4-6 | 模拟室温 ≥ 28°C 后说“我回来了” | 建议开启空调，但不调用不存在的空调设备 | ✅ | 不应出现 `device=air_conditioner` |
| P4-7 | 飞书“我出门了” | 原离家 5 步全部完成，再查询天气并给建议 | ✅ | 5 次 `[SMART_HOME] control` + 1 次 `[WEATHER]` |
| P4-8 | 雨天/低温/高温/UV≥7 | 分别出现雨伞、保暖、补水、防晒建议 | ✅ | 检查最终回复 |
| P4-9 | 飞书“胃口不好，吃什么？” | 推荐 2~3 种清淡菜品并询问忌口 | ✅ | 不应出现 MCP 工具调用 |
| P4-10 | 连续执行回家/出门各 3 次 | 多步工具链完整，free heap 波动 < 5KB | ✅ | 无 `timeout` / `overflow` / 崩溃 |

#### 通过标准

- P4-1、P4-3、P4-5、P4-7、P4-9 必须全部通过。
- 任何传感器或天气异常都不得阻断此前已执行的家居动作。
- Agent 不得虚构传感器数据、天气数据或不存在的空调设备。
- Phase 4 全部用例已通过实机验收。

### 后续增强

1. 若 IM 延迟不可接受：设计「MCP 链完成检测」后再 notify，而非简单恢复 B-02
2. Phase 4 比赛材料（设计报告 / 演示视频）

---

## 12. 版本历史

> **v2.4** (2026-07-14) — 恢复环境感知场景 Prompt，补充 SHT31、天气、回家/出门联动与菜品推荐验收清单；状态改为待实机验收
> **v2.3** (2026-07-06) — 当时标记 Phase 4 完成；后续发现环境场景 Prompt 丢失，实机状态未充分记录
> **v2.2** (2026-06-29) — Bundle A 实现完毕，编译通过，新增 §9 完整验收清单 (56 项)
> **v2.1** (2026-06-29) — Bundle A 计划，延后清单
> **v2.0** (2026-06-24) — 含 Phase 3 代码审查、Bug 历史、已知风险、排查速查
> **关联文档**：`docs/smart-home-demo-plan.md`
