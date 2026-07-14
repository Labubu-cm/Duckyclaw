# Smart Home DP 上报设计规格

**日期**: 2026-06-30
**状态**: 待审核
**关联**: Bundle A Prompt 优化

---

## 概述

目前 smart home 设备（灯、彩灯、窗帘、门铃）通过 MCP 工具本地控制 GPIO/PWM，涂鸦云无法感知设备状态。本需求在每次设备操作后及定时同步时，将设备状态上报到涂鸦云 DP，实现 App 端实时显示和反向控制。

## DP 映射（已在 IoT 平台创建）

| DP ID | 名称 | 类型 | 范围 | 代码常量 |
|-------|------|------|------|----------|
| 101 | `light_living` | bool | true/false | `DPID_LIGHT_LIVING` |
| 102 | `battery_percentage` | value | 0-100 | 保留，不修改 |
| 103 | `light_bedroom` | bool | true/false | `DPID_LIGHT_BEDROOM` |
| 104 | `color_bulb` | bool | true/false | `DPID_COLOR_BULB` |
| 105 | `color_bulb_rgb` | raw | `"R,G,B"` | `DPID_COLOR_BULB_RGB` |
| 106 | `curtain_angle` | value | 0-180 | `DPID_CURTAIN_ANGLE` |
| 107 | `doorbell` | bool | true/false | `DPID_DOORBELL` |

## 实现架构

### 上报链路

```
tool_smart_home.c 设备操作完成
  → smart_home_dp_report_single(device, value)
    → tuya_iot_dp_obj_report() 上报单个 DP
```

### 定时同步链路

```
tuya_main.c 30s 定时器
  → smart_home_sync_all()
    → 批量读取 s_state
    → tuya_iot_dp_obj_report() 上报 6 个 DP
```

### 反向控制链路（App → 设备）

```
涂鸦云下发 DP 101-107
  → TUYA_EVENT_DP_RECEIVE_OBJ
    → audio_dp_obj_proc() 新增 case 101-107
      → 调用 tool_smart_home 公开的 set 函数
        → GPIO/PWM 执行
        → smart_home_dp_report_single() 确认上报
```

## 代码变更

### 1. `src/tuya_main.c`

**新增 DP ID 常量**（约第 96 行 `DPID_VOLUME 3` 附近）：

```c
#define DPID_VOLUME          3
#define DPID_LIGHT_LIVING    101
#define DPID_LIGHT_BEDROOM   103
#define DPID_COLOR_BULB      104
#define DPID_COLOR_BULB_RGB  105
#define DPID_CURTAIN_ANGLE   106
#define DPID_DOORBELL        107
```

**新增公开函数 `smart_home_dp_report_single()`**：

参数：dp_id（DP ID）、device_type（设备类型枚举）、value（bool/int/string 按照类型分）

内部调用 `tuya_iot_dp_obj_report(client, devid, &dp_obj, 1, 0)` 上报单个 DP。

**新增 `smart_home_sync_all()`**：

批量读取 `tool_smart_home` 的 `SMART_HOME_STATE_T`，构造 `dp_obj_t[6]` 数组，一次上报全部。

**新增 30s 定时器**：

在 MQTT 连接后启动一个 `tal_sw_timer`，每 30 秒触发一次 `smart_home_sync_all()`。

**修改 `audio_dp_obj_proc()`**：

在已有的 `DPID_VOLUME` case 下新增 6 个 case，收到 App 指令后调用 tool_smart_home 的对应控制函数。

### 2. `tools/tool_smart_home.c`

**暴露状态只读接口**：

新增 `smart_home_get_state(SMART_HOME_STATE_T *out)` 函数，将 `s_state` 拷贝到 out。

**暴露控制函数供 tuya_main 调用**：

将 `__set_light_living()`、`__set_light_bedroom()`、`__set_color_bulb()`、`__set_color_bulb_raw()`、`__set_curtain_angle()`、`__set_doorbell()` 的 `static` 去掉，在 `tool_smart_home.h` 中声明。

### 3. `tools/tool_smart_home.h`

新增公开声明：

```c
typedef enum {
    SMART_HOME_DEV_LIGHT_LIVING,
    SMART_HOME_DEV_LIGHT_BEDROOM,
    SMART_HOME_DEV_COLOR_BULB,
    SMART_HOME_DEV_COLOR_BULB_RGB,
    SMART_HOME_DEV_CURTAIN,
    SMART_HOME_DEV_DOORBELL,
} SMART_HOME_DEV_E;

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool    light_living_on;
    bool    light_bedroom_on;
    bool    color_bulb_on;
    uint8_t color_r;
    uint8_t color_g;
    uint8_t color_b;
    uint8_t curtain_angle;
    bool    doorbell_ringing;
} SMART_HOME_STATE_T;

void smart_home_get_state(SMART_HOME_STATE_T *out);

void smart_home_set_light_living(bool on);
void smart_home_set_light_bedroom(bool on);
void smart_home_set_color_bulb(bool on);
void smart_home_set_color_bulb_rgb(uint8_t r, uint8_t g, uint8_t b);
void smart_home_set_curtain_angle(int angle);
void smart_home_set_doorbell(bool on);
```

### 上报时机

- **即时**：`smart_home_control` 每个 action 执行完成后，立即上报对应 DP
- **定时**：30 秒一次全量同步，兜底防止漏报
- **App 反向控制**：收到 DP 下发后，执行动作 + 上报确认

## 文件改动清单

| 文件 | 改动 |
|------|------|
| `src/tuya_main.c` | 新增 DPID 常量、`smart_home_dp_report_single()`、`smart_home_sync_all()`、30s 定时器、dp_obj_proc 扩展 |
| `tools/tool_smart_home.c` | 去掉 static 暴露控制函数、每个操作后加 dp_report 调用、新增 `smart_home_get_state()` |
| `tools/tool_smart_home.h` | 新增设备枚举、状态结构体、7 个公开函数声明 |

## 内存影响

- DP 上报：栈上 `dp_obj_t[6]` ≈ 96B，零 heap 分配
- 定时器：1 个 `TIMER_ID` handle
- 状态结构体：不新增，直接暴露现有 `s_state`
- 总计：≈ 100B 栈 + 0B heap

## 用户操作

在涂鸦 IoT 平台手动创建 DP 101-107（除 102 电池保留）。DP 107 `doorbell` 和 DP 106 `curtain_angle` 的属性已在上方表格确认。

## 测试

| 编号 | 测试项 | 预期 |
|------|--------|------|
| T1 | 飞书说"开灯" → 灯亮 → 涂鸦 App DP 101 显示 true | 即时更新 |
| T2 | 涂鸦 App 关掉 DP 101 → 设备灯灭 | 反向控制生效 |
| T3 | 飞书说"我回家了" → 3 个设备操作 → 3 个 DP 分别上报 | 场景多步各自上报 |
| T4 | 飞书说"彩灯调成蓝色 0,0,255" → DP 104=true, DP 105="0,0,255" | raw DP 上报 |
| T5 | 断电重启 → 30 秒后全量同步 → App 显示设备当前状态 | 定时同步兜底 |
| T6 | 串口日志出现 `[SMART_HOME] DP report: 101=1` | 上报成功日志 |
