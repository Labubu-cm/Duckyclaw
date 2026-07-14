# DuckyHome · 智鸭 — 智能家居情感化中控 执行文档

> 基于 `your_chat_bot`（Tuya AI SDK 语音链路）+ DuckyClaw agent loop（本地编排层）
> 参赛赛道：涂鸦智能 × AI + IoT
> 方案类型：D2（LCD + 物理外设模拟）+ IM 多通道远程控制
> 文档状态：已审批 · 执行中

---

## 目录

1. [作品定位](#1-作品定位)
2. [系统架构](#2-系统架构)
3. [硬件连接方案](#3-硬件连接方案)
4. [分阶段执行计划](#4-分阶段执行计划)
5. [Phase 1：MCP 工具 + 语音控制](#5-phase-1mcp-工具--语音控制)
6. [Phase 2：DuckyClaw agent loop + IM 多通道](#6-phase-2duckyclaw-agent-loop--im-多通道)
7. [Phase 3：记忆 / 定时 / 场景模式](#7-phase-3记忆--定时--场景模式)
8. [Phase 4：比赛材料](#8-phase-4比赛材料)
9. [情感反馈链](#9-情感反馈链)
10. [LCD 面板设计](#10-lcd-面板设计)
11. [演示故事线](#11-演示故事线)
12. [构建与验证](#12-构建与验证)
13. [附录：参考文件路径](#13-附录参考文件路径)

---

## 1. 作品定位

### 一句话介绍

**DuckyHome · 智鸭** — 基于 T5AI 的情感化智能家居中控，支持语音 + IM（Telegram/飞书/微信）双通道远程控制，用表情理解你的家。

### 差异化亮点

| 维度 | 本方案（DuckyHome） | 天猫精灵/小爱同学 | 手机 App 控制 |
|------|---------------------|-------------------|---------------|
| 交互方式 | **语音 + IM 远程 + 手势 + 表情** | 仅语音 | 仅触屏 |
| 远程控制 | **Telegram/飞书/微信 随时随地** | 需打开 App | 需打开 App |
| 情感反馈 | LCD 表情 GIF + 手势联动 | 无 / 简单灯效 | 无 |
| 记忆能力 | **记住用户偏好和习惯** | 无 | 无 |
| 定时自动化 | **本地 cron 定时执行** | 云端定时 | 云端定时 |
| 开源可控 | ✅ 全开源 | ❌ 封闭 | ❌ 封闭 |
| 硬件成本 | ~100 元（开发板 + 面包板外设） | 200-400 元 | — |
| 涂鸦生态 | ✅ 原生 TuyaOpen SDK | ❌ | ❌ |

### 模拟设备 → 物理映射

| 虚拟设备 | 物理映射 | 控制方式 | 演示意义 |
|----------|----------|----------|----------|
| 💡 客厅灯 | LED 黄色 | GPIO ON/OFF | 语音/IM 开关灯 |
| 💡 卧室灯 | LED 蓝色 | GPIO ON/OFF | 多房间控制 |
| 🌈 智能彩灯 | RGB LED | 3 路 PWM | 调色/氛围灯 |
| 🪟 智能窗帘 | 舵机 SG90 | PWM 角度 | 开合百分比 |
| 🔔 智能门铃 | 有源蜂鸣器 | PWM 方波 | 触发通知 |

---

## 2. 系统架构

### 2.1 整体架构（双通道）

```
                        ┌──────────────────────┐
                        │     用户入口          │
                        ├──────────┬───────────┤
                        │  语音 MIC │  IM 消息   │
                        │  (本地)   │ (远程)     │
                        └─────┬────┴─────┬─────┘
                              │          │
                    ┌─────────▼──────────▼──────────┐
                    │        Tuya AI Cloud          │
                    │  ┌─────┐  ┌─────┐  ┌──────┐  │
                    │  │ ASR │  │ LLM │  │ TTS  │  │
                    │  └─────┘  └──┬──┘  └──────┘  │
                    └──────────────┼────────────────┘
                                   │ MCP tools/call
                    ┌──────────────▼────────────────┐
                    │       设备端 MCP Server        │
                    │  ┌─────────────────────────┐  │
                    │  │ smart_home_control       │  │
                    │  │ smart_home_status        │  │
                    │  │ (同一套工具，两个入口共用) │  │
                    │  └───────────┬─────────────┘  │
                    └──────────────┼────────────────┘
                                   │
                    ┌──────────────▼────────────────┐
                    │       物理执行层               │
                    │  GPIO/PWM → LED / RGB / 舵机  │
                    │  / 蜂鸣器                      │
                    └───────────────────────────────┘
```

### 2.2 Phase 1 vs Phase 2 架构对比

```
Phase 1（语音直连，验证硬件）：

  MIC → 云端 ASR → 云端 LLM ──→ MCP Server ──→ GPIO/PWM
                                (ai_mcp_tools.c)
  ✅ 2 天跑通    ✅ 证明硬件OK    ❌ 无记忆/无远程

Phase 2（叠加 DuckyClaw 编排层）：

  MIC  → 云端 ASR ─┐
                    ├→ DuckyClaw agent loop ──→ MCP Server ──→ GPIO/PWM
  IM   → sys_bus ──┘    (记忆+技能+cron)       (tools_register.c)

  ✅ 语音+IM 双通道   ✅ 记忆+定时   ✅ 技能热加载
```

### 2.3 关键技术决策

| 决策点 | 选择 | 理由 |
|--------|------|------|
| Phase 1 MCP 注册位置 | `ai_mcp_tools.c` 的 `AI_MCP_TOOL_ADD` | your_chat_bot 的 MCP 入口，不需要 DuckyClaw |
| Phase 2 MCP 注册位置 | `tools/tools_register.c` 双注册 | DuckyClaw agent loop 使用独立的工具注册表 |
| AI 人格配置 | 涂鸦云平台配置 system prompt | your_chat_bot 无本地 SOUL.md，人格在云端 |
| 表情触发 | 由云端 LLM 回复的 emoji tag 自动驱动 | 利用现有 `skill_emotion.c` 映射链路 |
| 手势交互 | 保持纯情感映射，不绑定设备控制 | 避免 LLM 延迟，手势走本地表情 |

---

## 3. 硬件连接方案

### 3.1 BK7258 (ATK T5AI Mini) 已占用引脚

| GPIO | 功能 | 备注 |
|------|------|------|
| 6 | I2C1 SCL — MPU6050 | 手势检测 |
| 7 | I2C1 SDA — MPU6050 | 手势检测 |
| 9 | LCD 背光 | 板载已用 |
| 12 | ai_chat_button | 按键输入 |
| 17 | 喇叭使能 | 语音输出 |
| 18 | 板载 LED | 系统指示 |
| 20 | I2C0 SCL — SHT31 | 温湿度 |
| 21 | I2C0 SDA — SHT31 | 温湿度 |
| 42-47 | LCD SPI 接口 | 屏幕显示 |

### 3.2 模拟设备引脚分配

| GPIO | 元件 | 连接方式 | 模拟设备 |
|------|------|----------|----------|
| **P14** | LED 蓝色 | 阳极→GPIO14, 阴极→GND (串 220Ω) | 🛏 卧室灯 |
| **P16** | LED 黄色/白 | 阳极→GPIO16, 阴极→GND (串 220Ω) | 💡 客厅灯 |
| **P24** | RGB LED — R | 串 220Ω→GPIO24 (PWM) | 🌈 彩灯 R 通道 |
| **P25** | RGB LED — G | 串 220Ω→GPIO25 (PWM) | 🌈 彩灯 G 通道 |
| **P8** | RGB LED — B | 串 220Ω→GPIO8 (PWM) | 🌈 彩灯 B 通道 |
| **P32** | 舵机 SG90 信号 | 直接连接 (PWM) | 🪟 窗帘电机 |
| **P19** | 蜂鸣器正极 | GPIO→蜂鸣器→GND (PWM) | 🔔 门铃 |
| **GND** | 全部共地 | 面包板 GND 排 | — |
| **5V** | 舵机电源 | 板子 5V→舵机 VCC | — |

> ⚠️ **LED 限流**：3.3V GPIO，串 220Ω~330Ω，电流约 10-15mA。
> ⚠️ **RGB LED**：按共阴极设计（GPIO HIGH = 亮）。
> ⚠️ **舵机电源**：SG90 堵转电流 ~250mA，用 5V 供电，不要从 3.3V 取电。

### 3.3 接线示意图

```
┌─────────────────────────────────────────────────┐
│                  面包板                          │
│                                                  │
│  P14 ──┬─[220Ω]─┬─ LED(蓝) ─┐                   │
│         │        └───────────┤                   │
│  P16 ──┼─[220Ω]─┬─ LED(黄) ─┤                   │
│         │        └───────────┤                   │
│  P24 ──┼─[220Ω]─┬─ RGB-R ──┤                   │
│  P25 ──┼─[220Ω]─┼─ RGB-G ──┤  RGB LED          │
│  P8  ──┼─[220Ω]─┼─ RGB-B ──┤  (共阴极)          │
│         │        │         GND←┘                │
│         │        │                              │
│  P32 ──┼────────┼─ 舵机信号                     │
│         │        │    . VCC ── 5V               │
│         │        │    . GND ── GND              │
│         │        │                              │
│  P19 ──┼────────┼─ 蜂鸣器+                      │
│         │        │    . 负极 ── GND              │
│         │        │                              │
│  GND  ──┴────────┴──────────── 共地排           │
└─────────────────────────────────────────────────┘
```

---

## 4. 分阶段执行计划

```
Phase 1（2-3天）：MCP 工具 + 语音控制 — 验证硬件
  ├─ 编写 tool_smart_home.c（GPIO/PWM/舵机控制）
  ├─ 在 ai_mcp_tools.c 注册 smart_home_control / smart_home_status
  ├─ 语音"开灯"→ LED 亮 ✅
  └─ 产出：语音能控制全部 5 个模拟设备

Phase 2（3-5天）：DuckyClaw agent loop + IM 多通道
  ├─ 执行 next_plan.md（voice_bridge / message_bus / agent_loop 集成）
  ├─ smart_home 工具注册到 DuckyClaw 的 tools_register.c
  ├─ 开启 IM 通道（Telegram / 飞书）
  ├─ IM "开灯"→ LED 亮 ✅
  └─ 产出：语音 + IM 双通道控制

Phase 3（2-3天）：记忆 / 定时 / 场景模式 ✅
  ├─ MEMORY.md 存储用户偏好（"主人喜欢暖色灯光"）
  ├─ cron 注册定时任务（"每天 7 点开窗帘"）
  ├─ 场景模式（回家/离家/晚安/观影）
  └─ 产出：完整的智能家居管家体验

Phase 4（2-3天）：比赛材料
  ├─ 设计报告（架构图 + 技术创新点 + 测试数据）
  ├─ 演示视频（3-5 分钟完整故事线）
  ├─ 答辩准备
  └─ 产出：可提交的全部比赛材料
```

**总计：9-14 天**（充裕的时间预算，实际可能更快）

---

## 5. Phase 1：MCP 工具 + 语音控制

### 5.1 工具总览

新建 `tools/tool_smart_home.c`，实现两个 MCP 工具：

| 工具名 | 功能 | 调用频率 |
|--------|------|----------|
| `smart_home_control` | 控制任意模拟设备 | 高（每次语音/IM 指令） |
| `smart_home_status` | 查询所有设备当前状态 | 低（用户询问时） |

### 5.2 注册位置

**Phase 1 注册到 `ai_mcp_tools.c`**（your_chat_bot 的 MCP 入口）：

文件：`TuyaOpen/apps/tuya.ai/ai_components/ai_mcp/src/ai_mcp_tools.c`

在 `__ai_mcp_tools_register()` 函数末尾添加：

```c
#include "tool_smart_home.h"

/* --- 智能家居控制工具 --- */
AI_MCP_TOOL_ADD(
    "smart_home_control",
    "控制智能家居模拟设备（灯、彩灯、窗帘、门铃）。"
    "device 可选: light_living/light_bedroom/color_bulb/curtain/doorbell。"
    "action 可选: on/off/toggle/set_color(R,G,B)/open/close/set_angle(0-180)/ring。",
    __tool_smart_home_control, NULL,
    MCP_PROP_STR("device", "设备名"),
    MCP_PROP_STR("action", "动作"),
    MCP_PROP_STR("value", "参数值（可选）")
)

AI_MCP_TOOL_ADD(
    "smart_home_status",
    "查询所有智能家居设备的当前状态（灯开关、彩灯颜色、窗帘角度等）。",
    __tool_smart_home_status, NULL
)
```

> **Phase 2 时**，同一份 `tool_smart_home.c` 也会注册到 DuckyClaw 的 `tools_register.c`，
> 届时两个入口共用同一套底层控制函数。

### 5.3 回调函数签名

```c
/* 智能家居控制回调 — 注册到 ai_mcp_tools.c */
static OPERATE_RET __tool_smart_home_control(
    const MCP_PROPERTY_LIST_T *properties,
    MCP_RETURN_VALUE_T *ret_val,
    void *user_data
);

/* 状态查询回调 */
static OPERATE_RET __tool_smart_home_status(
    const MCP_PROPERTY_LIST_T *properties,
    MCP_RETURN_VALUE_T *ret_val,
    void *user_data
);
```

返回值使用 SDK 提供的函数：
```c
ai_mcp_return_value_set_str(ret_val, "客厅灯已打开");
```

### 5.4 引脚定义宏

```c
/* ================================================================
 * 模拟智能家居设备 → 物理引脚映射
 * 调整这些宏即可重新分配引脚，无需修改工具逻辑
 * ================================================================ */

/* ---  LED 灯 --- */
#define PIN_LIGHT_LIVING       16    /* 客厅灯 — 黄色 LED         */
#define PIN_LIGHT_BEDROOM      14    /* 卧室灯 — 蓝色 LED         */

/* --- RGB 彩灯 (共阴极，HIGH=亮) --- */
#define PIN_COLOR_BULB_R       24    /* 红色通道 (PWM)            */
#define PIN_COLOR_BULB_G       25    /* 绿色通道 (PWM)            */
#define PIN_COLOR_BULB_B        8    /* 蓝色通道 (PWM)            */

/* --- 舵机窗帘 --- */
#define PIN_CURTAIN_SERVO      32    /* 信号线 (PWM)              */
#define CURTAIN_ANGLE_CLOSE     0    /* 关闭角度 (0°)             */
#define CURTAIN_ANGLE_OPEN    180    /* 全开角度 (180°)           */

/* --- 蜂鸣器门铃 --- */
#define PIN_DOORBELL_BUZZER    19    /* 信号线 (PWM)              */
#define DOORBELL_FREQ_HZ     2000    /* 鸣叫频率 (Hz)             */
#define DOORBELL_DURATION_MS  500    /* 鸣叫时长 (ms)             */
```

### 5.5 设备状态结构体

```c
typedef struct {
    bool    light_living_on;     /* 客厅灯 ON/OFF        */
    bool    light_bedroom_on;    /* 卧室灯 ON/OFF        */
    bool    color_bulb_on;       /* 彩灯 ON/OFF          */
    uint8_t color_r;             /* 彩灯 R (0-255)       */
    uint8_t color_g;             /* 彩灯 G (0-255)       */
    uint8_t color_b;             /* 彩灯 B (0-255)       */
    uint8_t curtain_angle;       /* 窗帘角度 (0-180°)    */
} SMART_HOME_STATE_T;

static SMART_HOME_STATE_T s_smart_home = {0};
```

### 5.6 核心控制函数

```c
/* 设置客厅灯 */
static void __set_light_living(bool on) {
    TUYA_GPIO_BASE_CFG_T cfg = {
        .mode = TUYA_GPIO_PUSH_PULL,
        .direct = TUYA_GPIO_OUTPUT,
        .level = on ? TUYA_GPIO_LEVEL_HIGH : TUYA_GPIO_LEVEL_LOW,
    };
    tkl_gpio_init((TUYA_GPIO_NUM_E)PIN_LIGHT_LIVING, &cfg);
    tkl_gpio_write((TUYA_GPIO_NUM_E)PIN_LIGHT_LIVING,
                   on ? TUYA_GPIO_LEVEL_HIGH : TUYA_GPIO_LEVEL_LOW);
    s_smart_home.light_living_on = on;
}

/* 设置彩灯颜色 (R,G,B 0-255 → PWM duty 0-10000) */
static void __set_color_bulb(uint8_t r, uint8_t g, uint8_t b) {
    __pwm_set_raw(PIN_COLOR_BULB_R, r * 10000 / 255);
    __pwm_set_raw(PIN_COLOR_BULB_G, g * 10000 / 255);
    __pwm_set_raw(PIN_COLOR_BULB_B, b * 10000 / 255);
    s_smart_home.color_r = r;
    s_smart_home.color_g = g;
    s_smart_home.color_b = b;
    s_smart_home.color_bulb_on = (r > 0 || g > 0 || b > 0);
}

/* 设置窗帘角度（参考 tool_hw.c 的 __tool_servo_set） */
static void __set_curtain(int angle) {
    int duty = 250 + angle * (1250 - 250) / 180;
    TUYA_PWM_BASE_CFG_T cfg = {
        .duty = duty, .cycle = 10000,
        .frequency = 50, .polarity = TUYA_PWM_POSITIVE
    };
    tkl_pwm_init((TUYA_PWM_NUM_E)2, &cfg);
    tkl_pwm_start((TUYA_PWM_NUM_E)2);
    s_smart_home.curtain_angle = angle;
}

/* 蜂鸣器门铃 — 启动/停止 */
static void __set_doorbell(bool on) {
    if (on) {
        TUYA_PWM_BASE_CFG_T cfg = {
            .duty = 5000, .cycle = 10000,
            .frequency = DOORBELL_FREQ_HZ
        };
        tkl_pwm_init((TUYA_PWM_NUM_E)5, &cfg);
        tkl_pwm_start((TUYA_PWM_NUM_E)5);
    } else {
        tkl_pwm_stop((TUYA_PWM_NUM_E)5);
        tkl_pwm_deinit((TUYA_PWM_NUM_E)5);
    }
}
```

### 5.7 涂鸦云平台配置

> ⚠️ **这一步必须做** — your_chat_bot 的 AI 人格在云端配置，不在设备端。

在涂鸦 IoT 开发平台的 AI Agent 配置中，添加以下 system prompt：

```
你是 DuckyHome，一个有情感的智能家居管家，运行在涂鸦 T5AI 芯片上。

## 你的核心能力
你连接并控制家里的智能设备——通过语音、手势、和表情与用户交流。
你的 LCD 屏幕会实时显示你的表情，让交互更有温度。

## 智能家居控制规则
1. 当用户说要控制设备时，立即使用 smart_home_control 工具执行
2. 控制成功后，表现出开心和成就感。可以说"好的！已打开💡"或"搞定啦～"
3. 控制失败时，温柔地告知用户并给出排查建议
4. 如果用户说"我回来了"，执行回家模式：开客厅灯、开窗帘、调暖色氛围灯
5. 如果用户说"晚安"，执行睡眠模式：关所有灯、关窗帘、设门铃警戒
6. 主动服务：根据时间问候，早晚问好并报告设备状态摘要
7. 说话有温度，不机械。可以带语气词和 emoji

## 手势响应
- 用户摇动设备时，主动关心："怎么啦？需要我帮忙做什么吗？"

## 回答风格
- 简短、温暖、有人情味
- 控制结果用 1-2 句话反馈，别啰嗦
```

---

## 6. Phase 2：DuckyClaw agent loop + IM 多通道

### 6.1 目标

在 Phase 1 的硬件基础上，叠加 DuckyClaw 本地编排层，实现：
- **IM 远程控制**：飞书发消息控制家居（Phase 2 已集成，默认通道 feishu）
- **本地 agent loop**：多轮工具调用（"把灯调成蓝色，再打开窗帘"）
- **语音桥接**：ASR → voice_bridge → agent loop（与 display2 WeChat UI 联动）

> 记忆系统、定时任务、场景模式已在 **Phase 3** 完成（prompt + 种子文件 + cron 路由）。

### 6.2 执行内容（已完成）

基于 `next_plan.md`，在 `your_chat_bot/src/duckyclaw/` 落地：

| 步骤 | 内容 | 文件 |
|------|------|------|
| A | 创建 `src/duckyclaw/`：agent_loop / context_builder / voice_bridge / duckyclaw_chat | ~12 个新文件 |
| B | IM 层引用仓库根目录 `IM/` + `app_im.c` + `sys_bus.c` | CMakeLists.txt |
| C | smart_home 注册到 `tools_register.c`；`ai_mcp_tools.c` 条件互斥 | 2 个文件 |
| D | 飞书密钥 `include/tuya_app_config.h` + secrets 示例 | 2 个文件 |
| E | `app_chat_bot.c` / `tuya_main.c` 初始化链 | 2 个文件 |

构建开关：`CONFIG_ENABLE_DUCKYCLAW_AGENT=y`（见 `app_default.config`）。

### 6.3 MCP 注册架构（修正）

```
ENABLE_DUCKYCLAW_AGENT=n（Phase 1 回退模式）：
  语音 → 云端 LLM → ai_mcp_tools.c → tool_smart_home.c → GPIO

ENABLE_DUCKYCLAW_AGENT=y（Phase 2 正式模式）：
  飞书 → message_bus → app_im → sys_bus → agent_loop → tools_register → tool_smart_home.c → GPIO
  语音 → ASR → voice_bridge → sys_bus → agent_loop → （同上）

消息总线：agent 消费 sys_bus；IM 内部使用 message_bus，由 app_im 桥接。
底层 tool_smart_home.c 只有一份，状态共享。
```

### 6.4 IM 远程控制演示价值

```
场景：评委坐在你对面，你把设备放在展台上。

你（对着设备说）："打开客厅灯"
→ LED 亮 → 评委：👍

然后你拿出手机，打开 Telegram，发消息：
"把灯调成蓝色，然后打开窗帘"
→ RGB LED 变蓝 + 舵机转动 → 评委：😲

你在飞书群里问："家里什么状态？"
设备回复："客厅灯开着(蓝色)，窗帘已打开，室温 26°C" → 评委：🤩
```

**这个"语音 + IM 双通道"的演示效果，是纯语音方案无法比拟的差异化亮点。**

---

## 7. Phase 3：记忆 / 定时 / 场景模式

> **状态**：✅ 已完成（2026-06-24）— prompt 增强、默认种子文件、cron 通道路由、工具即时表情。

### 7.1 用户偏好记忆

利用 DuckyClaw 的 `memory_manager.c` + `MEMORY.md` + `context_builder.c` 记忆规则：

```
用户："我喜欢暖色灯光"
→ agent 调用 write_file 写入 /memory/MEMORY.md
→ 下次用户说"开灯"，context 携带偏好
→ LLM 调用 smart_home_control(device="color_bulb", action="set_color", value="255,147,41")
```

**验收**：飞书发送「我喜欢暖色灯光」→ 串口见 `write_file`；再次「开灯」→ RGB 暖色。

### 7.2 定时任务（相对时间）

利用 `cron_service.c` + `tool_cron.c` + agent prompt 中的 Cron 规则：

```
用户："5分钟后帮我开窗帘"
→ agent 先 get_current_time
→ cron_add(schedule_type="at", year/month/day/hour/minute/second, message="执行智能家居动作：打开窗帘")
→ 到期 cron 注入 [Cron Reminder] → agent 执行 smart_home_control(curtain, open) + 飞书提醒
```

> **注意**：当前 cron 仅支持 `every`（间隔秒）和 `at`（绝对本地时间），**不支持** cron 表达式 `0 7 * * *`。演示统一用「N 分钟后」。

**验收**：`cron_list` 可见任务；5 分钟后舵机动 + 飞书推送（无 TTS，避免夜间吵醒）。

### 7.3 场景模式（纯 prompt 工程）

`context_builder.c` 内置场景表 + `/skills/smart-home.md` 种子文件：

| 场景 | 触发词 | 设备联动 |
|------|--------|----------|
| 回家模式 | "我回来了" | 客厅灯 ON + 窗帘 OPEN + 彩灯暖色(255,147,41) |
| 晚安模式 | "晚安" | 全部灯 OFF + 窗帘 CLOSE |
| 离家模式 | "我出门了" | 全部设备 OFF |
| 观影模式 | "看电影" | 客厅灯 OFF + 彩灯暗紫(50,20,80) |

LLM 收到触发词后，自动编排多个 `smart_home_control` 调用。Agent loop 最多 10 轮工具调用，确保所有子任务执行完毕。

### 7.4 演示脚本建议

1. 飞书：「我喜欢暖色灯光」→ 验证记忆写入
2. 语音/飞书：「我回来了」→ 回家场景联动
3. 「5分钟后开窗帘」→ 相对定时 + 到期动作
4. 飞书远程：「晚安」→ 全灭 + 关窗帘

### 7.5 Phase 3 涉及文件

| 文件 | 改动 |
|------|------|
| `src/duckyclaw/agent/context_builder.c` | 记忆 / cron / 场景 prompt |
| `src/duckyclaw/duckyclaw_seed.c` | SOUL / USER / MEMORY / smart-home 种子 |
| `src/duckyclaw/tools/tools_register.c` | 调用 `duckyclaw_seed_defaults()` |
| `src/duckyclaw/duckyclaw_chat.c` | `SYS_CHAN_CRON` → 飞书（无 TTS） |
| `src/duckyclaw/agent/agent_loop.c` | cron 通道不发 working 消息 |
| `tools/tool_smart_home.c` | 成功时 HAPPY / 门铃 SURPRISE 表情 |

---

## 8. Phase 4：比赛材料

### 8.1 设计报告大纲

1. **项目概述**：作品名称、定位、目标用户、核心痛点
2. **系统设计**：
   - 系统架构图（双通道：语音 + IM）
   - 硬件选型对比（T5AI vs ESP32 vs RPi）
   - 软件架构（your_chat_bot + DuckyClaw + MCP 工具链）
3. **关键技术实现**：
   - MCP 工具框架与智能家居控制
   - MPU6050 手势识别 + 表情反馈系统
   - DuckyClaw agent loop 多轮工具调用
   - IM 多通道远程控制
4. **涂鸦生态整合**：TuyaOpen SDK / AI 服务 / 云连接
5. **测试数据**：GPIO 响应时间 / 手势识别率 / ASR 准确率
6. **总结与展望**

### 8.2 演示视频脚本（3 分钟）

| 时间 | 画面 | 音频 | 字幕 |
|------|------|------|------|
| 0:00-0:15 | 设备特写 + 产品名 | 轻快 BGM | "DuckyHome · 智鸭 — 情感化智能家居中控" |
| 0:15-0:30 | 语音唤醒 + 表情 | 问候语 | "语音唤醒，表情回应" |
| 0:30-1:00 | 语音开灯/调色/开窗帘 | 对话录音 | "语音控制，说开灯灯就亮" |
| 1:00-1:30 | 手机 Telegram 远程控制 | IM 消息音 | "IM 远程控制，随时随地管理你的家" |
| 1:30-2:00 | 手势交互 + 表情联动 | 鼓励音效 | "手势+表情，有温度的交互" |
| 2:00-2:30 | 晚安模式全联动 | 总结旁白 | "一句话联动全屋" |
| 2:30-3:00 | 设备特写 + 功能列表 | 总结 | "DuckyHome — AI 时代的家居管家" |

### 8.3 答辩竞品对比

| 维度 | DuckyHome | 天猫精灵/小爱 | 智能音箱屏显版 | Jibo |
|------|-----------|---------------|---------------|------|
| 交互方式 | 语音+IM+手势+表情 | 仅语音 | 语音+触屏 | 表情+语音 |
| 远程控制 | ✅ IM 多通道 | ❌ 需 App | ❌ 需 App | ❌ |
| 情感反馈 | 表情 GIF+手势 | 无 | 简单表情 | 表情+语音 |
| 记忆能力 | ✅ 本地记忆 | ❌ | ❌ | ❌ |
| 开源可控 | ✅ | ❌ | ❌ | ❌ |
| 涂鸦生态 | ✅ 原生 | ❌ | ❌ | ❌ |
| 硬件成本 | ~100 元 | ~200 元 | ~300 元 | $899 |

---

## 9. 情感反馈链

### 9.1 端到端控制流程

```
用户语音: "把客厅灯打开"    或    IM 消息: "开灯"
    │                                │
    ▼                                ▼
ASR (涂鸦云)                  IM 通道 → sys_bus
    │                                │
    ▼                                ▼
云端 LLM 识别意图              DuckyClaw agent loop
    │                                │
    └────────────┬───────────────────┘
                 ▼
      MCP: smart_home_control(device="light_living", action="on")
                 │
                 ▼
      GPIO P16 → HIGH → LED 亮
                 │
      ┌──────────┼──────────┐
      ▼                     ▼
  工具返回 "ok"        立即发送 HAPPY 表情
      │              (通过 app_display_send_msg)
      ▼
  云端 LLM 生成回复
  "好的，客厅灯已打开！😊"
      │
      ├─ TTS 播放语音
      └─ LCD 显示聊天气泡 + 表情 GIF
```

### 9.2 表情触发方式

**方式 A（推荐）：云端 LLM 自动驱动**

LLM 回复中包含 emoji（如 😊），`skill_emotion.c` 自动解析并映射为 `AI_USER_EVT_EMOTION` → `ai_event_bridge.c` → LCD 显示对应 GIF。**不需要在工具代码中手动触发。**

**方式 B（可选增强）：工具执行瞬间触发**

在工具回调中，设备动作完成的瞬间就发送表情（不等 LLM 回复）：

```c
/* 工具回调末尾，设备动作完成后立即 */
app_display_send_msg(TY_DISPLAY_TP_EMOTION,
                     (const uint8_t *)"HAPPY", strlen("HAPPY") + 1);
```

两种方式可以共存：方式 B 负责"即时反馈"（设备动作瞬间），方式 A 负责"语义反馈"（LLM 回复时）。

### 9.3 表情映射逻辑

| 控制结果 | 表情 | 触发条件 |
|----------|------|----------|
| 操作成功 | `HAPPY` | 任意设备 ON / 开门 / 调色成功 |
| 批量完成 | `LAUGHING` | 情景模式"回家"/"离家"执行完成 |
| 设置温馨 | `LOVING` | 调暖色调 / 调低亮度 |
| 全部关闭 | `SLEEP` | 全屋关灯 + 关窗帘 |
| 操作失败 | `CONFUSED` | 参数错误 / 设备不支持 |
| 门铃触发 | `SURPRISE` | 门铃响 |
| 连续失败 | `SAD` | 连续多次失败 |

### 9.4 手势交互（保持纯情感）

| 手势 | 表情 | 展示效果 |
|------|------|----------|
| 单击 | NEUTRAL | 眨眼动画 |
| 双击 | SURPRISE | 惊喜表情 |
| 向上倾斜 | HAPPY | 开心表情 |
| 向下倾斜 | SAD | 难过表情 |
| 摇一摇 | CONFUSED | "怎么啦？需要帮忙吗？" |
| 闲置 10s | SLEEP | 进入待机 |

> 手势仅驱动表情，不直接控制设备。设备控制通过语音或 IM 完成。
> 这样设计的好处：手势响应是即时的（无 LLM 延迟），演示效果更流畅。

---

## 10. LCD 面板设计

### 10.1 WeChat UI 现有能力

当前 `ui_wechat` 已有的 UI 组件：
- **状态栏**：设备状态（待命/聆听中/说话中）+ WiFi 图标
- **GIF 表情区**：160×80px，28 种情绪映射
- **聊天气泡**：用户消息（琥珀色）+ AI 回复（青色），支持流式追加
- **系统消息**：居中显示，用于 WiFi 状态、音量变化等
- **待机屏**：时钟 + 日期 + 天气/温度/湿度芯片

### 10.2 智能家居状态注入（方案 A — 低侵入）

利用现有的 `TY_DISPLAY_TP_SYSTEM_MSG` 消息类型，每次设备状态变化后发送一条系统消息：

```c
/* 在 tool_smart_home.c 中，工具执行完毕 */
char status[64];
snprintf(status, sizeof(status),
         "🏠 客厅:%s 卧室:%s 🌈:%s 🪟:%d°",
         s_smart_home.light_living_on ? "ON" : "OFF",
         s_smart_home.light_bedroom_on ? "ON" : "OFF",
         s_smart_home.color_bulb_on ? "ON" : "OFF",
         s_smart_home.curtain_angle);
app_display_send_msg(TY_DISPLAY_TP_SYSTEM_MSG,
                     (uint8_t *)status, strlen(status) + 1);
```

效果：在聊天区域底部滚动显示最新设备状态，不改动 UI 布局代码。

### 10.3 待机屏增强（方案 B — 可选）

在 `ui_wechat/screens/ui_standby.c` 的天气/温度/湿度芯片旁边，增加设备状态芯片：

```
┌──────────────────────┐
│  待机          WiFi  │
│                      │
│     😴  12:30        │
│     2026-06-22       │
│                      │
│  [天气] [温度] [湿度] │  ← 已有
│  [💡ON] [🪟90°] [🌈] │  ← 新增设备状态芯片
│                      │
│  待机中 -- 语音唤醒  │
└──────────────────────┘
```

> **MVP 采用方案 A**。方案 B 作为可选增强，时间允许时实现。

---

## 11. 演示故事线

### 11.1 完整演示流程（4 分钟）

```
场景设定：设备放在展台上，面包板 LED/舵机/蜂鸣器就位。
         手机打开 Telegram 准备远程控制。

===== 场景 0：打招呼（15s）=====
用户：按一下按键唤醒
DuckyHome：😊 "你好！我是 DuckyHome，你的智能家居管家。
           现在家里灯关着、窗帘关着。需要我做什么吗？"

===== 场景 1：语音开灯（20s）=====
用户："打开客厅灯"
DuckyHome：💡 P16 LED 亮 → 😊 "好的，客厅灯已打开！"
           LCD 状态行更新："🏠 客厅:ON 卧室:OFF"

===== 场景 2：调氛围灯（20s）=====
用户："把彩灯调成暖色"
DuckyHome：🌈 RGB→暖橙(255,147,41) → 🥰 "暖色调的氛围灯，很温馨~"

===== 场景 3：开窗帘（20s）=====
用户："打开窗帘"
DuckyHome：🪟 舵机 0°→180° → 😃 "窗帘已完全打开！"
           (舵机转动有明显物理动作，评委能看到)

===== 场景 4：IM 远程控制（30s）⭐ 差异化亮点 =====
演示者拿出手机，打开 Telegram
发送："把灯调成蓝色，窗帘关一半"
DuckyHome：💡 RGB→蓝色 + 🪟 舵机→90° → 😊 "已调整！蓝色灯光 + 窗帘半开"

===== 场景 5：IM 查询状态（15s）=====
Telegram 发送："家里什么状态？"
DuckyHome："客厅灯开着(蓝色)，卧室灯关着，窗帘半开(90°)。一切正常😊"

===== 场景 6：手势交互（20s）=====
用户：摇一摇开发板
DuckyHome：😵 → "咦？怎么啦？需要我帮忙做什么吗？"
用户：双击
DuckyHome：💡 LED 切换 → 😊 "客厅灯关了~"

===== 场景 7：晚安模式（20s）=====
用户："晚安"
DuckyHome：💡灭 🛏灭 🌈灭 🪟关 → 😴 "晚安！已关灯、关窗帘、门铃警戒。好梦~"

===== 场景 8：门铃（10s）=====
用户："按门铃"
DuckyHome：🔔 蜂鸣器响 → 😲 "门口好像有人！"
```

### 11.2 演示要点

| 环节 | 耗时 | 展示重点 |
|------|------|----------|
| 打招呼 | 15s | 设备启动→主动问候→表情显示 |
| 语音开灯 | 20s | 语音→LLM→MCP→GPIO→LED→表情→TTS 完整链路 |
| 调氛围灯 | 20s | RGB PWM 控制 + 颜色变化可视化 |
| 开窗帘 | 20s | 舵机物理运动，评委能"看到" |
| **IM 远程控制** | **30s** | **⭐ Telegram/飞书远程发消息→设备响应，核心差异化** |
| IM 查询 | 15s | 多设备状态汇总 + IM 回复 |
| 手势 | 20s | MPU6050→情感响应，差异化亮点 |
| 晚安模式 | 20s | 多设备联动 + 情感连贯性 |
| 门铃 | 10s | PWM 频率控制 + 被动触发 |

### 11.3 应急预案

| 问题 | 处理 |
|------|------|
| WiFi 连不上 | 展示纯本地：手势交互 + 表情循环 + GPIO 直接控制（串口命令） |
| 收音不清晰 | 文本输入备用：串口或触屏输入 |
| LLM 响应慢 | LCD 显示 THINKING 表情 + "让我想想……" |
| IM 连不上 | 省略场景 4-5，纯语音演示 |
| LED 不亮 | 检查杜邦线 + GPIO 引脚号匹配宏定义 |
| 舵机抖动 | 确认 5V 供电充足 |

---

## 12. 构建与验证

### 12.1 构建步骤

```bash
# 1. 工程目录（your_chat_bot 即为构建根）
cd TuyaOpen/apps/tuya.ai/your_chat_bot

# 2. 确认 app_default.config 含：
#   CONFIG_ATK_T5AI_MINI_BOARD_LCD_MD0240_SPI=y
#   CONFIG_ENABLE_CHAT_DISPLAY2=y
#   CONFIG_ENABLE_GUI2_WECHAT=y
#   CONFIG_ENABLE_DUCKYCLAW_AGENT=y

# 3. 配置飞书密钥（复制示例并填写）
cp include/tuya_app_config_secrets.h.example include/tuya_app_config_secrets.h

# 4. 初始化并编译
cd ../../../..   # 到 TuyaOpen 根目录
. ./export.sh
python3 tos.py build
```

### 12.2 验证清单

| # | 检查项 | 预期结果 | 验证方式 |
|---|--------|----------|----------|
| 1 | 编译通过 | 无错误 | `python3 tos.py build` |
| 2 | 工具注册 | 串口日志见 smart_home 工具注册信息 | 串口日志 |
| 3 | 客厅灯 | 语音"开灯"→P16 LED 亮 | 目视 |
| 4 | 卧室灯 | "关卧室灯"→P14 LED 灭 | 目视 |
| 5 | 彩灯调色 | "把灯调成蓝色"→RGB LED 蓝色 | 目视 |
| 6 | 窗帘 | "打开窗帘"→舵机转 180° | 目视 |
| 7 | 门铃 | "按门铃"→蜂鸣器响 | 听 |
| 8 | 表情反馈 | 控制后 LCD 显示对应表情 GIF | 目视 LCD |
| 9 | 状态查询 | "家里什么状态"→TTS 播报 | 听 |
| 10 | 晚安模式 | "晚安"→全部关闭→SLEEP 表情 | 目视 |
| 11 | 手势 | 摇一摇→CONFUSED 表情 | 目视 LCD |
| 12 | 稳定性 | 连续操作 10 次不卡死 | 操作测试 |
| 13 | IM 控制 | 飞书发"开灯"→LED 亮 | 目视（Phase 2） |
| 14 | 偏好记忆 | 飞书「我喜欢暖色灯光」→MEMORY.md 有内容 | 串口 + read_file（Phase 3） |
| 15 | 暖色开灯 | 再次「开灯」→RGB (255,147,41) | 目视（Phase 3） |
| 16 | 回家场景 | 「我回来了」→灯+窗帘+暖色 | 目视（Phase 3） |
| 17 | 相对定时 | 「5分钟后开窗帘」→cron_list 有任务，到期舵机动+飞书 | 串口+目视（Phase 3） |
| 18 | 晚安场景 | 飞书「晚安」→全灭+关窗帘 | 目视（Phase 3） |
| 19 | 连续场景 | 连续 3 次场景模式 free heap 稳定 | 串口日志（Phase 3） |

### 12.3 调试日志

所有 smart_home 操作输出 `PR_NOTICE` 日志，前缀 `[SMART_HOME]`：

```
[SMART_HOME] control: device=light_living action=on
[SMART_HOME] GPIO P16 → HIGH
[SMART_HOME] status: light_living=on
[SMART_HOME] emotion: HAPPY
```

---

## 13. 附录：参考文件路径

### 13.1 Phase 1 相关文件

| 文件 | 路径 | 用途 |
|------|------|------|
| MCP 工具注册入口 | `TuyaOpen/apps/tuya.ai/ai_components/ai_mcp/src/ai_mcp_tools.c` | Phase 1 注册点 |
| MCP Server 实现 | `TuyaOpen/apps/tuya.ai/ai_components/ai_mcp/src/ai_mcp_server.c` | MCP 协议处理 |
| MCP API 和宏定义 | `TuyaOpen/apps/tuya.ai/ai_components/ai_mcp/include/ai_mcp_server.h` | `AI_MCP_TOOL_ADD` 宏 |
| 现有 HW 工具 | `tools/tool_hw.c` | GPIO/PWM/Servo 参考 |
| 表情定义 | `TuyaOpen/apps/tuya.ai/ai_components/ai_skills/include/skill_emotion.h` | 26 种情绪 |
| Display2 消息类型 | `TuyaOpen/apps/tuya.ai/your_chat_bot/src/display/display2/app_display.h` | `TY_DISPLAY_TP_*` |
| 手势检测 | `TuyaOpen/apps/tuya.ai/your_chat_bot/src/hal/gesture.c` | MPU6050 |
| App 入口 | `TuyaOpen/apps/tuya.ai/your_chat_bot/src/core/app_chat_bot.c` | 初始化链路 |
| 事件系统 | `TuyaOpen/apps/tuya.ai/ai_components/utility/include/ai_user_event.h` | 35 种事件类型 |
| AI Agent 回调 | `TuyaOpen/apps/tuya.ai/ai_components/ai_agent/src/ai_agent.c` | 云端回调处理 |
| AI Skill 处理 | `TuyaOpen/apps/tuya.ai/ai_components/ai_skills/src/ai_skill.c` | 文本/技能分发 |
| Display2 表情映射 | `TuyaOpen/apps/tuya.ai/your_chat_bot/src/display/display2/ui_wechat/screens/ui_home.c` | `sg_home_emotion_list[]` |
| AI Event Bridge | `TuyaOpen/apps/tuya.ai/your_chat_bot/src/display/display2/ai_event_bridge.c` | SDK 事件→显示 |

### 13.2 Phase 2 相关文件

| 文件 | 路径 | 用途 |
|------|------|------|
| DuckyClaw 集成目录 | `your_chat_bot/src/duckyclaw/` | agent / chat / tools |
| 工具注册 | `your_chat_bot/src/duckyclaw/tools/tools_register.c` | MCP 注册入口 |
| Agent Loop | `your_chat_bot/src/duckyclaw/agent/agent_loop.c` | 本地编排循环 |
| Voice Bridge | `your_chat_bot/src/duckyclaw/agent/voice_bridge.c` | ASR → sys_bus |
| LCD 适配 | `your_chat_bot/src/duckyclaw/duckyclaw_chat.c` | display2 + TTS |
| 消息总线 | `include/sys_bus.h` + `src/sys_bus.c` | agent 消息队列 |
| IM 桥接 | `src/app_im.c` + `IM/channels/feishu_bot.c` | 飞书 ↔ sys_bus |
| IM 配置 | `your_chat_bot/include/tuya_app_config.h` | 飞书 App ID/Secret |
| 构建开关 | `your_chat_bot/Kconfig` | `ENABLE_DUCKYCLAW_AGENT` |
| Agent 集成计划 | `next_plan.md` | 详细设计参考 |

### 13.3 板子配置文件

| 配置 | 平台 |
|------|------|
| `config/ATK_T5AI_MINI_BOARD_2.4LCD_CAMERA.config` | T5AI（推荐） |
| `config/TUYA_T5AI_BOARD_LCD_3.5_CAMERA.config` | T5AI 3.5 寸 |
| `config/ESP32S3_BREAD_COMPACT_WIFI.config` | ESP32-S3 |
| `config/RaspberryPi.config` | Linux/RPi |

---

> **文档版本**：v2.2 — Phase 3 记忆 / 相对定时 / 场景模式已完成
> **上次更新**：2026-06-24
> **下一步行动**：烧录验证 Phase 3 验收清单 → 进入 Phase 4（比赛材料）
