# DuckyClaw 快速入门 · ATK T5AI Mini

> 在正点原子 ATK T5AI Mini 开发板上从零到跑通 DuckyClaw。这是本项目功能最完整的硬件平台——支持 LCD 显示、语音交互（ASR/TTS）、摄像头、手势传感器和多种外设。

## 硬件配置

| 项目 | 型号/规格 | 接口 |
|------|---------|------|
| **主控** | ATK T5AI Mini (BK7258, 双核 ARM Cortex-M) | — |
| **屏幕** | 2.4寸 TFT LCD | SPI |
| **板载按键** | P12（唤醒/对话按钮） | GPIO |
| **SHT31** | 温湿度传感器 | I2C0 (P20=SCL, P21=SDA, addr 0x44) |
| **MPU6050** | 六轴加速度+陀螺仪 | I2C (addr 0x68) |
| **舵机 ×2** | SG90 | PWM（50Hz，如 P32/P34 等） |
| **外接外设** | LED、蜂鸣器、RGB LED 等 | GPIO / PWM |

> 开发板购买：[正点原子 ATK T5AI Mini](https://item.taobao.com/item.htm?id=...)
> 默认构建配置：`config/ATK_T5AI_MINI_BOARD_2.4LCD_CAMERA.config`

## 前置准备

### 1. 系统依赖

**Windows（推荐）：**

```bash
# 安装 Git、Python 3
# 下载并安装 MinGW 或使用 WSL2
```

**Ubuntu/Debian（Linux/WSL）：**

```bash
sudo apt install git python3 python3-venv python3-pip cmake ninja-build
```

### 2. 获取源码

```bash
git clone https://github.com/tuya/DuckyClaw.git
cd DuckyClaw
git submodule update --init
```

### 3. 安装 TuyaOpen SDK 依赖

```bash
cd TuyaOpen
python3 -m venv .venv
source .venv/bin/activate    # Windows: .venv\Scripts\activate
pip install -r requirements.txt
```

## 编译固件

### 1. 配置构建环境

```bash
# 回到 DuckyClaw 根目录
. ./export.sh                # Windows PowerShell: . .\export.sh
```

> 每打开新终端都要执行一次 `export.sh`。

### 2. 选择 ATK T5AI Mini 板型

```bash
# 从 config/ 中复制对应板型配置
cp config/ATK_T5AI_MINI_BOARD_2.4LCD_CAMERA.config app_default.config
```

### 3. 配置涂鸦云密钥

```bash
cp include/tuya_app_config_secrets.h.example include/tuya_app_config_secrets.h
```

编辑 `include/tuya_app_config_secrets.h`，填入以下必填字段：

| 字段 | 获取方式 | 说明 |
|------|---------|------|
| `TUYA_PRODUCT_ID` | [涂鸦 IoT 平台](https://iot.tuya.com/) → 创建产品 | 产品 ID（PID） |
| `TUYA_OPENSDK_UUID` | [涂鸦云 → 购买 SDK](https://platform.tuya.com/purchase/index?type=6) | SDK 授权 UUID |
| `TUYA_OPENSDK_AUTHKEY` | 同上 | SDK 授权密钥 |
| `IM_SECRET_CHANNEL_MODE` | — | `"feishu"` 推荐；可选 `"telegram"` / `"discord"` |

IM 通道令牌也在该文件中配置。ATK T5AI Mini 支持全部 5 个通道（飞书/Telegram/Discord/微信/QQ Bot），推荐先用飞书。

### 4. 编译

```bash
cd TuyaOpen
python3 tos.py build
```

首次编译会自动下载 T5AI 工具链（ARM GCC）和 SDK 依赖，耗时 3–10 分钟。编译输出：

```
dist/your_chat_bot_<version>/your_chat_bot_QIO_<version>.bin
```

> 如果编译过程中弹出平台更新交互提示，创建以下文件可跳过：
> ```bash
> mkdir -p .cache && touch .cache/.dont_prompt_update_platform
> ```

## 烧录

### 方法一：命令行烧录（推荐）

1. 将 ATK T5AI Mini 通过 **USB 线** 连接电脑
2. 确认串口设备号：

```bash
# Linux
ls /dev/ttyUSB* 或 ls /dev/ttyACM*

# Windows（设备管理器查看 COM 端口）
```

3. 烧录：

```bash
cd TuyaOpen
python3 tos.py flash -p /dev/ttyUSB0    # Linux
# 或
python3 tos.py flash -p COM3             # Windows
```

### 方法二：串口下载工具

如果使用正点原子提供的烧录工具（如 BK7258 烧录器）：

1. 将固件 `.bin` 文件加载到工具
2. 按住开发板上的 **BOOT** 键
3. 按一下 **RESET** 键，然后松开 **BOOT** 键
4. 点击烧录按钮
5. 烧录完成后按 RESET 重启

## 验证运行

### 1. 串口监视

```bash
cd TuyaOpen
python3 tos.py monitor -p /dev/ttyUSB0
# Windows: 使用 Putty / MobaXterm / Arduino IDE Serial Monitor
# 波特率 115200, 8N1
```

### 2. 正常启动日志

```
[I] [sys_bus] sys_bus initialized
[I] [agent] Agent loop initialized
[I] [agent] Agent loop task started
[I] [mqtt] Device MQTT Connected!
[I] [feishu] feishu ws online!
```

### 3. 关键检查点

| 日志 | 含义 | 如果未出现 |
|------|------|-----------|
| `sys_bus initialized` | 系统总线就绪 | 检查是否有其他初始化失败 |
| `Agent loop task started` | 代理循环运行中 | 检查堆栈设置或 OOM |
| `Device MQTT Connected!` | 涂鸦云连接成功 | 检查 WiFi 配置和 PID/UUID/AuthKey |
| `feishu ws online!` | 飞书通道上线 | 检查飞书 App ID/Secret |
| `DuckyHome MCP tools registered` | 工具注册成功 | 编译时是否开启了对应模块 |

看到 `feishu ws online!` 后，即可在飞书上向机器人发消息对话。

### 4. 基础功能测试

在飞书（或其他已配置的 IM）上发送：

| 消息 | 预期 |
|------|------|
| "你好" | AI 问候，LCD 显示表情 |
| "现在几点？" | 返回当前时间（已同步涂鸦云时区） |
| "查一下室温" | 调用 `read_sensor`，返回 SHT31 读数 |
| "打开客厅灯" | 控制面包板设备（需按外设接线配置） |

## 外设接线参考

### 面包板智能家居套件（smart_home 工具）

| 外设 | 引脚 | 说明 |
|------|------|------|
| 蓝色 LED（卧室灯） | P14 | GPIO 输出 |
| 黄色 LED（客厅灯） | P16 | GPIO 输出 |
| RGB LED（彩灯） | P24(R)/P25(G)/P8(B) | 3 路 PWM |
| 舵机 1（窗帘） | P32 | PWM, 50Hz |
| 舵机 2（百叶窗） | P34 或其它 PWM 引脚 | 需自行映射 |
| 蜂鸣器（门铃） | P19 | PWM, 2000Hz |

### 传感器

| 传感器 | 接口 |
|--------|------|
| SHT31（温湿度） | I2C0: P20(SCL), P21(SDA), addr 0x44 |
| MPU6050（六轴） | I2C: addr 0x68（需确认是否已启用支持） |

> 注意：I2C 设备共享同一条总线，不支持热插拔——接线确认无误后再上电。

## 配置说明

### 开启硬件 MCP 工具

当前 `ATK_T5AI_MINI_BOARD_2.4LCD_CAMERA.config` **默认不包含** `ENABLE_HARDWARE_MCP`。如果你需要直接用 `gpio_write`、`i2c_scan`、`adc_read`、`pwm_set` 等通用硬件工具（而不是通过 Lua 或 smart_home 间接控制），在最上方增加一行：

```
CONFIG_ENABLE_HARDWARE_MCP=y
```

然后重新编译。

### 语音功能

ATK T5AI Mini 支持语音输入（ASR）和语音播报（TTS），默认配置已启用：

```
CONFIG_ENABLE_COMP_AI_AUDIO_CODEC_OPUS=y
```

唤醒词默认："你好涂鸦"。按键唤醒：P12（板载按键）。

### 手势功能（MPU6050）

ATK 配置已启用：

```
CONFIG_ENABLE_GESTURE=y
```

该功能使用 MPU6050 检测设备姿态，可触发表情/动作反馈。

## 常见问题

### 飞书收不到消息？
- 检查 `IM_SECRET_CHANNEL_MODE` 是否为 `"feishu"`
- 检查 `IM_SECRET_FS_APP_ID` 和 `IM_SECRET_FS_APP_SECRET` 是否正确
- 串口日志搜索 `feishu ws` 确认连接状态
- 首次使用前，先在飞书内向机器人发一条消息（用于获取 chat_id）

### WiFi 连接失败？
- 检查涂鸦云密钥（PID/UUID/AuthKey）是否正确
- 串口查看 WiFi 相关日志确认连接过程
- 可通过 CLI 命令 `reset_netcfg` 重置网络配置后重试

### 烧录失败？
- 确认选择了正确的串口号
- 按住 BOOT 键上电再试
- 检查 USB 线是否为数据线（非充电线）

### 舵机不动？
- 确认舵机信号线接了正确的 PWM 引脚（如 P32）
- 确认供电足够（SG90 需要 5V，不要从 3.3V 引脚取电）
- `smart_home_control` 输入 `curtain` / `open`

## 下一步

- [技能文档目录](docs/skills/) — 阅读全部 10 个 MCP 工具的能力说明
- [Lua 沙箱](docs/skills/lua_run.md) — 在设备上直接跑内联 Lua 脚本
- [智能家居设备控制](docs/skills/smart_home.md) — smart_home 工具详解
- [硬件外设控制](docs/skills/hardware.md) — GPIO/I2C/PWM/UART/ADC 工具详解（需开启 `ENABLE_HARDWARE_MCP`）
- [CHANGELOG](CHANGELOG.md) — 版本历史和发布说明
