# Smart Home — 智能家居设备控制

让代理通过 MCP 工具控制 T5AI 面包板上的 5 个模拟智能家居设备：客厅灯、卧室灯、彩色灯泡、窗帘和门铃。

> 这份文件既是给 LLM 读的能力说明，也可以原样写到运行时 `skills/` 目录（`/spiffs/skills/smart_home.md` 或 `/sdcard/skills/smart_home.md`），由 `skill_loader` 扫描后纳入 system prompt 摘要。

## When to use

- 用户要求控制具体设备（"打开客厅灯""关窗帘""把彩灯设成红色"）——用 `smart_home_control`。
- 用户要求查询所有设备状态（"家里设备什么状态""客厅灯开着吗"）——用 `smart_home_status`。
- 多步场景联动（"我回来了"→开灯+开窗+调色；"晚安"→全关）——在单次 AI 回合内链式多次调 `smart_home_control`。

**不要**用它来：

- 控制非模拟设备的真实 IoT 产品（这个工具控制的是面包板上的 LED/舵机/蜂鸣器）。
- 通过 `smart_home_control` 读状态——查询请用 `smart_home_status`。
- 设置不存在的设备或动作——会被返回友好错误消息。

## How to use

调用工具：`smart_home_control`（控制）、`smart_home_status`（查询状态）。

### `smart_home_control`

控制一个模拟智能家居设备。

| 参数 | 类型 | 必须 | 说明 |
|------|------|------|------|
| `device` | string | 是 | 设备名（见下表） |
| `action` | string | 是 | 动作（见下表情景矩阵） |
| `value` | string | 否 | 可选参数值 |

**设备与动作对照表：**

| 设备名 | 物理硬件 | 引脚 | 支持的动作 |
|--------|---------|------|-----------|
| `light_living` | 黄色 LED | P16 | `on`, `off`, `toggle` |
| `light_bedroom` | 蓝色 LED | P14 | `on`, `off`, `toggle` |
| `color_bulb` | RGB LED（3 路 PWM） | P24(R)/P25(G)/P8(B) | `on`, `off`, `toggle`, `set_color` |
| `curtain` | 舵机 SG90 | P32 | `open`(180°), `close`(0°), `set_angle` |
| `doorbell` | 有源蜂鸣器 | P19 | `ring`(响), `stop`(停) |

**特殊动作说明：**

- `set_color` — 需要 `value` 参数，格式为 `"R,G,B"`，各通道 0–255。例如 `"255,0,0"` 红色，`"255,147,41"` 暖色。
- `set_angle` — 需要 `value` 参数，角度 0–180。例如 `"90"` 半开。`open` 等价于 `set_angle` 180，`close` 等价于 0。
- `toggle` — 翻转开关状态（仅 `light_living`、`light_bedroom`、`color_bulb` 支持）。

### `smart_home_status`

查询全部设备状态。无参数。

返回示例：
```
DEVICE STATUS:
- light_living: ON
- light_bedroom: OFF
- color_bulb: ON (R=255, G=147, B=41)
- curtain: 90°
- doorbell: OFF
```

## Examples

### 例 1：打开客厅灯

```json
{
  "device": "light_living",
  "action": "on"
}
```

返回：
```
OK: light_living → ON
```

### 例 2：关闭卧室灯

```json
{
  "device": "light_bedroom",
  "action": "off"
}
```

返回：
```
OK: light_bedroom → OFF
```

### 例 3：翻转彩色灯泡

```json
{
  "device": "color_bulb",
  "action": "toggle"
}
```

返回：
```
OK: color_bulb → OFF (was ON)
```

或：
```
OK: color_bulb → ON (was OFF)
```

### 例 4：设置彩灯颜色为暖色

```json
{
  "device": "color_bulb",
  "action": "set_color",
  "value": "255,147,41"
}
```

返回：
```
OK: color_bulb set_color R=255 G=147 B=41
```

### 例 5：打开窗帘到 90°

```json
{
  "device": "curtain",
  "action": "set_angle",
  "value": "90"
}
```

返回：
```
OK: curtain → 90°
```

### 例 6：按门铃

```json
{
  "device": "doorbell",
  "action": "ring"
}
```

返回：
```
OK: doorbell → RINGING
```

### 例 7：查询所有设备状态

```
smart_home_status
```

返回：
```
DEVICE STATUS:
- light_living: OFF
- light_bedroom: ON
- color_bulb: ON (R=255, G=147, B=41)
- curtain: 90°
- doorbell: OFF
```

### 例 8：错误——未知设备

```json
{
  "device": "air_conditioner",
  "action": "on"
}
```

返回：
```
Error: unknown device 'air_conditioner'. Available: light_living, light_bedroom, color_bulb, curtain, doorbell
```

### 例 9：错误——非法动作

```json
{
  "device": "curtain",
  "action": "set_color"
}
```

返回：
```
Error: action 'set_color' not supported for 'curtain'
```

## Tips

- **`color_bulb` 的 `on` 会恢复上一次的 RGB 值**——如果之前设成了红色（255,0,0），关掉再开仍然是红色，不是默认白色。首次上电默认值为暖白（255,255,255）。
- **`color_bulb` 关闭通过设 R=G=B=0 实现**，而非停用 PWM 通道。因此重新 `on` 可以恢复颜色。
- **`curtain` 角度映射**：0°=完全关闭、90°=半开、180°=完全打开。舵机内部线性插值。
- **`doorbell` 的 `ring` 启动 2000 Hz 方波（50% 占空比）**，`stop` 停用 PWM。不会自动停止，需要主动调用 `stop`。
- **工具成功执行后会触发设备状态变更回调**——用于 DP 上报（涂鸦云网关）、LCD 表情反馈（HAPPY/SURPRISE）。
- **`smart_home_status` 返回的是内部缓存的状态**——不是实时读硬件电平，但理论上与实际一致（因为所有控制都经过 `smart_home_control`）。
- **场景联动（如"晚安→全关"）需在单次 AI 回合内连续调用多次 `smart_home_control`**——依赖云端 AI 在单次 MCP 回合中链式调多个工具的能力，见 CLAUDE.md 中的 inner loop 说明。
