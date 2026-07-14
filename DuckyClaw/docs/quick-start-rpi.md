# DuckyClaw 快速入门 · Raspberry Pi

> 在 Raspberry Pi 4/5 / CM4/CM5 上从零到跑通 DuckyClaw。树莓派版本功能完整——支持全通道 IM、远程 Shell 执行、传感器、天气查询和语音交互。

## 硬件需求

| 项目 | 推荐型号 |
|------|---------|
| **主板** | Raspberry Pi 4 (≥2GB) / Raspberry Pi 5 / CM4 / CM5 |
| **存储** | microSD 卡 (≥16GB, Class 10) 或 NVMe (CM4/CM5) |
| **系统** | Raspberry Pi OS (Bookworm) 或 Ubuntu Server 24.04 LTS |
| **USB 麦克风**（可选） | 用于 ASR 语音输入 |
| **扬声器**（可选） | 3.5mm 音频口或 USB 音箱，用于 TTS 播报 |
| **外设**（可选） | 通过 GPIO 连接的 LED/传感器/舵机等 |

> 提示：树莓派是 DuckyClaw 功能最完整的平台——exec 工具在 RPi 上可用，支持全部 5 个 IM 通道，且可通过 GPIO 直接控制外设。

## 前置准备

### 1. 系统依赖

```bash
# 安装构建工具
sudo apt update
sudo apt install git python3 python3-venv python3-pip cmake ninja-build \
                 build-essential pkg-config libssl-dev

# （可选）语音功能额外依赖
sudo apt install alsa-utils libasound2-dev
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
source .venv/bin/activate
pip install -r requirements.txt
```

## 编译

### 1. 配置构建环境

```bash
# 初始化 TuyaOpen 环境
. ./export.sh
```

> 每打开新终端都要执行一次 `export.sh`。

### 2. 选择树莓派板型

```bash
# 回到项目根目录
cp config/RaspberryPi.config app_default.config
```

### 3. 配置涂鸦云密钥

```bash
cp include/tuya_app_config_secrets.h.example include/tuya_app_config_secrets.h
```

编辑 `include/tuya_app_config_secrets.h`，填入以下必填字段：

| 字段 | 获取方式 | 说明 |
|------|---------|------|
| `TUYA_PRODUCT_ID` | [涂鸦 IoT 平台](https://iot.tuya.com/) → 创建产品 | 产品 ID |
| `TUYA_OPENSDK_UUID` | [涂鸦云 → 购买 SDK](https://platform.tuya.com/purchase/index?type=6) | SDK 授权 UUID |
| `TUYA_OPENSDK_AUTHKEY` | 同上 | SDK 授权密钥 |
| `IM_SECRET_CHANNEL_MODE` | — | `"feishu"` / `"telegram"` / `"discord"` / `"weixin"` / `"qqbot"` |

IM 通道令牌等也在该文件中配置。树莓派支持全部 5 个通道。

### 4. 编译

```bash
cd TuyaOpen
python3 tos.py build
```

首次编译会自动下载工具链和 SDK 依赖，约 5–10 分钟。输出为原生 Linux ELF 二进制文件。

### 5. 输出文件

```
dist/your_chat_bot_<version>/your_chat_bot   # 可执行文件
```

## 运行

### 1. 复制到目标设备（如交叉编译）

如果在 PC 上交叉编译后传到树莓派：

```bash
scp dist/your_chat_bot_<version>/your_chat_bot pi@<rpi-ip>:/home/pi/
```

### 2. 直接运行

```bash
# 在树莓派终端
cd /home/pi
./your_chat_bot
```

程序需要以**有网络权限的用户**运行。首次启动会自动连接涂鸦云。

### 3. 启动日志（正常）

```
[I] [sys_bus] sys_bus initialized
[I] [agent] Agent loop initialized
[I] [agent] Agent loop task started
[I] [mqtt] Device MQTT Connected!
[I] [feishu] feishu ws online!
```

等待 `MQTT Connected!` 后，即可通过配置的 IM 通道对话。

## 验证功能

### 基础通信

| 动作 | 预期 |
|------|------|
| 在飞书/Telegram/Discord 上发消息 | 设备在几秒内回复 |
| "现在几点？" | 返回当前本地时间 |
| "你好" | AI 问候回复 |

### Shell Exec（树莓派独占功能）

通过 IM 执行 Shell 命令（RPi 专属）：

| 命令 | 预期 |
|------|------|
| "帮我查一下磁盘空间" | 返回 `df -h` 结果 |
| "系统运行多久了？" | 返回 `uptime` 结果 |

### GPIO 外设控制（需接线）

如果树莓派 GPIO 上连接了 LED，通过 IM 控制：

| 命令 | 预期 |
|------|------|
| "把 GPIO17 设成高电平" | LED 点亮 |
| "读一下 GPIO17" | 返回当前电平 |

## 语音功能（可选）

### 硬件连接

1. **麦克风** — 插入 USB 麦克风或通过 3.5mm 接口连接耳麦
2. **扬声器** — 连接 USB 音箱或 3.5mm 音箱

### 测试音频

```bash
# 测试录音
arecord -d 3 test.wav
aplay test.wav

# 确认 ALSA 设备
arecord -l
```

### 启用语音

确保 `RaspberryPi.config` 中包含以下配置项：

```
CONFIG_ENABLE_COMP_AI_AUDIO_CODEC_OPUS=y
CONFIG_ENABLE_AUDIO_ALSA=y
```

如已包含，启动后自动启用语音功能。

## Raspberry Pi 注意事项

### 支持的 IM 通道（全部）

| 通道 | 方式 | 说明 |
|------|------|------|
| 飞书 (Feishu) | WebSocket | 推荐，低延迟 |
| Telegram | HTTPS 轮询 | 稳定可靠 |
| Discord | WebSocket Gateway | 适合社区 |
| 微信 (Weixin) | HTTPS 轮询 | 需要企业微信 iLink Bot |
| QQ Bot | WebSocket | QQ 频道机器人 |

### 已知限制

- **GPIO 引脚号** — RPi 上使用 BCM 引脚编号（不是物理排针号），与 T5AI 的 P0-P55 规范不同
- **exec 命令安全性** — `shell_exec` 通过 `/bin/sh -c` 执行，所有命令都允许（无白名单），注意不要暴露到不受信任的网络
- **ASR 精度** — 语音识别质量取决于麦克风和环境噪音，建议在较安静环境中使用
- **树莓派 5** — 已在 RPi 5 上验证通过；RPi 4 需确认 GPIO 库兼容性

### 调试技巧

1. **日志级别** — 编译时通过 Kconfig 可调整日志详细度；默认 `PR_DEBUG` 级别已覆盖关键事件
2. **停止运行** — 按 `Ctrl+C` 优雅停止程序
3. **开机自启（Systemd）**：

```bash
# 创建 systemd 服务
sudo tee /etc/systemd/system/duckyclaw.service << 'EOF'
[Unit]
Description=DuckyClaw AI Agent
After=network.target

[Service]
ExecStart=/home/pi/your_chat_bot
WorkingDirectory=/home/pi
Restart=on-failure
RestartSec=5
User=pi

[Install]
WantedBy=multi-user.target
EOF

sudo systemctl enable duckyclaw
sudo systemctl start duckyclaw
```

4. **跳过平台更新提示**：

```bash
mkdir -p .cache && touch .cache/.dont_prompt_update_platform
```

## 下一步

- [技能开发指南](README.md#插件技能开发) — 添加自定义能力
- [docs/quick-start-esp32s3.md](docs/quick-start-esp32s3.md) — 如果也需要在 ESP32-S3 上部署
- [Lua 沙箱](docs/skills/lua_run.md) — 在设备上运行内联 Lua 脚本
- [智能家居外设](docs/skills/smart_home.md) — 通过 MCP 工具控制面包板外设
