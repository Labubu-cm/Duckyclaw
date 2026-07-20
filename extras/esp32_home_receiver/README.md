# ESP32-WROOM-32 无线家居接收端

本工程与 `your_chat_bot` 的 UDP 智能家居后端配套。ESP32 与 T5AI 连接同一个手机热点；ESP32 监听 UDP 4210，T5AI 监听 UDP 4211。

原来的“窗帘舵机”已替换为“空调直流风扇电机”。协议设备号仍为 `0x04`，以兼容现有无线帧，但名称和参数已改为空调风速 `0-100%`。

## 接线

| 设备 | ESP32 引脚 | 接法 |
|---|---:|---|
| 客厅灯 | GPIO16 | 串联 220-330 Ω 电阻后接 LED |
| 卧室灯 | GPIO17 | 串联 220-330 Ω 电阻后接 LED |
| RGB 红/绿/蓝 | GPIO25/26/27 | 各串联 220-330 Ω，共阴极接 GND |
| 电机 PWM/ENA | GPIO18 | 接 L298N/TB6612 等驱动板的 ENA/PWMA |
| 电机方向 IN1 | GPIO32 | 接驱动板 IN1/AIN1 |
| 电机方向 IN2 | GPIO33 | 接驱动板 IN2/AIN2 |

不要把直流电机直接接到 ESP32 GPIO。电机必须由 H 桥驱动板和独立电源供电，驱动板 GND、ESP32 GND、电机电源负极必须共地。程序固定一个旋转方向，用 20 kHz PWM 调速；关机时 PWM=0 且 IN1/IN2 都为低电平。

## 热点配置

复制 `include/secrets.h.example` 为 `include/secrets.h`，填写：

```c
#define HOME_WIFI_SSID     "手机热点名称"
#define HOME_WIFI_PASSWORD "手机热点密码"
```

## 构建与烧录

```powershell
cd D:\Tuya\DuckyClaw\extras\esp32_home_receiver
pio run
pio run -t upload
pio device monitor
```

## 手机单字节测试

`ENABLE_LEGACY_OPCODE_TEST=1` 时，可以向 ESP32 的 UDP 4210 端口发送：

| 字节 | 动作 |
|---:|---|
| `0x00` / `0x01` | 客厅灯开 / 关 |
| `0x02` / `0x03` | 卧室灯开 / 关 |
| `0x04` / `0x05` | 空调开（默认 60%）/ 关 |
| `0x06` | 空调风速 30% |
| `0x07` | 空调风速 60% |
| `0x08` | 空调风速 100% |

正式与 T5AI 联调时使用带 CRC、序号和 ACK 的 14 字节协议帧。
