# Hardware — 外设控制

让代理在 T5AI 板子上直接控制硬件外设：GPIO 读写、I2C 总线扫描、ADC 采样、UART 收发、PWM 输出和舵机角度控制。

> 这份文件既是给 LLM 读的能力说明，也可以原样写到运行时 `skills/` 目录（`/spiffs/skills/hardware.md` 或 `/sdcard/skills/hardware.md`），由 `skill_loader` 扫描后纳入 system prompt 摘要。

## When to use

- 需要直接控制 GPIO 引脚（点亮 LED、读按键、控制继电器/蜂鸣器等）——用 `gpio_write` / `gpio_read`。
- 需要扫描 I2C 总线上有哪些设备（调试新外设、确认传感器地址）——用 `i2c_scan`。
- 需要读取模拟值（光线传感器、电位器等）——用 `adc_read`。
- 需要通过 UART 与串口外设通信（GPS 模块、串口屏、单片机）——用 `uart_write` / `uart_read`。
- 需要输出固定频率的 PWM 信号（控制 LED 亮度、有源蜂鸣器音调）——用 `pwm_set`。
- 需要控制标准舵机（SG90 等 50 Hz 伺服电机）的角度——用 `servo_set`。

**不要**用它来：

- 做高速、连续的数据流（如音频 I2S 输出、高速 SPI 通信）——单次 MCP 工具调用的延迟在百微秒到毫秒级。
- 同时操作大量引脚（如 8 个 LED 同时闪烁）——建议用 Lua + `lua_gpio` + `lua_delay` skill 组合实现循环序列。
- 跨脚本保持引脚状态——每次 `gpio_write` / `pwm_set` 后硬件电平保持，但需注意冲突（两个工具写同一引脚）。

## How to use

T5AI 引脚编号为 P0–P55（`pin` 参数接受 0–55 的整数）。各功能有支持的引脚子集，传递不支持的引脚时会返回详细错误说明。

### `gpio_write`

将引脚设为推挽输出并驱动高/低电平。

| 参数 | 类型 | 必须 | 默认 | 说明 |
|------|------|------|------|------|
| `pin` | int | 是 | — | 引脚号 0–55 |
| `level` | int | 是 | 0 | 输出电平：1 = HIGH（高电平），0 = LOW（低电平） |

返回：`ok: P<n> set to HIGH/LOW`

所有 T5AI 引脚都支持 GPIO 输出。

### `gpio_read`

将引脚设为上拉输入并读取电平。

| 参数 | 类型 | 必须 | 说明 |
|------|------|------|------|
| `pin` | int | 是 | 引脚号 0–55 |

返回：`P<n>: HIGH` 或 `P<n>: LOW`

所有 T5AI 引脚都支持 GPIO 输入（内部上拉）。

### `i2c_scan`

在指定 I2C 总线（SCL/SDA 引脚对）上扫描设备，返回找到的 7 位地址。

| 参数 | 类型 | 必须 | 说明 |
|------|------|------|------|
| `scl_pin` | int | 是 | SCL 引脚号 |
| `sda_pin` | int | 是 | SDA 引脚号 |

有效的 T5AI I2C 引脚对：
| SCL | SDA | I2C 端口 |
|-----|-----|----------|
| P20 | P21 | I2C0 |
| P6  | P7  | I2C1 |
| P14 | P15 | I2C1 |
| P38 | P39 | I2C1 |
| P42 | P43 | I2C1 |

返回示例：`I2C scan (SCL=P20,SDA=P21): found 2 device(s) at 0x44,0x77`

### `adc_read`

读取引脚上的 12 位 ADC 采样值。

| 参数 | 类型 | 必须 | 说明 |
|------|------|------|------|
| `pin` | int | 是 | 支持 ADC 的引脚号 |

支持的 ADC 引脚：P25, P24, P23, P28, P22, P21, P8, P0, P1, P12, P13

返回示例：`ADC P25: 2048 (12-bit, 0-4095)`

### `uart_write`

通过 UART 2（115200 8N1）发送字符串。

| 参数 | 类型 | 必须 | 说明 |
|------|------|------|------|
| `data` | string | 是 | 要发送的文本 |

T5AI 默认引脚：P30 = RX, P31 = TX。UART 在首次使用时自动初始化。

返回：`uart: sent N bytes`

### `uart_read`

读取 UART 2 接收缓冲区中的所有数据。

无参数。

返回：收到的字符串，或 `uart: no data`（缓冲区为空）。

### `pwm_set`

在支持的引脚上输出 1000 Hz PWM。

| 参数 | 类型 | 必须 | 默认 | 说明 |
|------|------|------|------|------|
| `pin` | int | 是 | — | PWM 引脚号 |
| `duty` | int | 是 | 5000 | 占空比 1–10000（10000 = 100%） |

支持 PWM 的引脚：P18, P24, P32, P34, P36, P19, P8, P9, P25, P33, P35, P37

返回示例：`ok: P24 (PWM1) started, duty=5000/10000 (50.00%), freq=1000Hz`

### `servo_set`

控制舵机角度（50 Hz PWM，脉宽 0.5–2.5 ms 对应 0°–180°）。

| 参数 | 类型 | 必须 | 默认 | 说明 |
|------|------|------|------|------|
| `pin` | int | 是 | — | 连接舵机信号线的引脚 |
| `angle` | int | 是 | 90 | 目标角度 0–180° |

支持 PWM 的引脚都可以用于舵机（与 `pwm_set` 相同的引脚列表）。

返回示例：`ok: P32 servo at 90° (duty=750)`

## Examples

### 例 1：点亮 LED（GPIO 输出）

```json
{
  "pin": 10,
  "level": 1
}
```

返回：
```
ok: P10 set to HIGH
```

### 例 2：读取按键状态（GPIO 输入）

```json
{
  "pin": 12
}
```

返回（按下时为低电平）：
```
P12: LOW
```

### 例 3：扫描 I2C 总线

```json
{
  "scl_pin": 20,
  "sda_pin": 21
}
```

返回：
```
I2C scan (SCL=P20,SDA=P21): found 1 device(s) at 0x44
```

### 例 4：PWM 调 LED 亮度

```json
{
  "pin": 24,
  "duty": 2500
}
```

返回：
```
ok: P24 (PWM1) started, duty=2500/10000 (25.00%), freq=1000Hz
```

### 例 5：舵机转到 90°

```json
{
  "pin": 32,
  "angle": 90
}
```

返回：
```
ok: P32 servo at 90° (duty=750)
```

### 例 6：向串口发 AT 指令

```json
{
  "data": "AT+GMR\r\n"
}
```

返回：
```
uart: sent 9 bytes
```

随后 `uart_read` 返回：
```
AT+GMR
AT version:...
```

### 例 7：错误——不支持的引脚

```json
{
  "pin": 99,
  "level": 1
}
```

返回：
```
error: pin P99 is out of range, T5 supports P0-P55
```

## Tips

- **引脚号指板载引脚编号**（P0–P55），不是 GPIO port 编号，也不是物理排针位置。请参考具体板型的引脚图。
- **`gpio_write` 每次调用都会重新 init**——所以对同一引脚先写 HIGH 再写 LOW 是安全的，但每次的 `tkl_gpio_init` 有微小开销。
- **`gpio_read` 使用内部上拉**——适用于读按键（按下为 LOW），不适合读开路状态（浮空可能读到不确定值）。
- **PWM 引脚不可复用**——如果先用 `pwm_set` 驱 P24，然后试图用 `gpio_read` 读 P24，硬件行为未定义。同一引脚不要同时用于两种功能。
- **`i2c_scan` 使用 100 kHz 标准速率**，扫完整个地址空间（0x03–0x77）约需几十毫秒。
- **UART 2 默认 115200 8N1**，目前不支持波特率或参数配置。如果外设需要其他波特率，需要修改 `tool_hw.c` 编译参数。
- **舵机角度线性映射**：0°→脉宽 0.5 ms、90°→1.5 ms、180°→2.5 ms。标准 SG90 在此范围内可靠工作。
