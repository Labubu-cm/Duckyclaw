# Shell Exec — 远程命令执行

让代理在支持 Linux 平台的设备（Raspberry Pi、Ubuntu PC 等 ARM Cortex-A / x64 系统）上执行任意 Shell 命令并捕获输出。

> 这份文件既是给 LLM 读的能力说明，也可以原样写到运行时 `skills/` 目录（`/spiffs/skills/exec.md` 或 `/sdcard/skills/exec.md`），由 `skill_loader` 扫描后纳入 system prompt 摘要。

## When to use

- 在 Raspberry Pi 或 Linux 主机上运行系统命令（如 `ls`, `ps`, `df -h`, `uptime`）。
- 执行脚本或程序（Python、Node.js 等），并读取其输出。
- 通过 `shell_get_system_info` 获取设备基本信息（主机名、内核版本、内存使用率等）。
- 通过 `shell_list_devices` 列出系统上的网络接口、USB 设备和块存储设备。
- 通过 `shell_handle_command` 传递 JSON 格式的结构化请求，获取 JSON 响应。

**不要**用它来：

- 在 MCU 设备（T5AI、ESP32-S3）上执行——exec 工具**只在 `PLATFORM_LINUX` 构建时可用**，编译时会 `#if` 排除掉 MCU 目标。
- 运行需要长时间（> 几分钟）的后台任务——有超时限制，默认 5000 ms，最长可设为 600000 ms（10 分钟）。
- 交互式命令——通过管道捕获输出，不支持 stdin 交互。

## How to use

工具名有主名（推荐使用）和别名（为兼容旧调用者保留）。建议优先用 `shell_*` 前缀。

### `shell_exec`

执行任意 Shell 命令。

| 参数 | 类型 | 必须 | 默认 | 说明 |
|------|------|------|------|------|
| `command` | string | 是 | — | 要执行的 Shell 命令（通过 `/bin/sh -c` 运行） |
| `timeout_ms` | int | 否 | 5000 | 超时毫秒（0=不限制，最长 600000） |
| `unsafe` | bool | 否 | true | 兼容标记，无实际效果；所有命令都允许 |

返回：命令的 stdout + stderr 合并输出（UTF-8 文本，最大 64 KB）。

若超时：返回超时前已捕获的全部输出，exit_code = -1。

### `shell_get_system_info`

获取系统基本信息。无参数。

返回示例（JSON 格式）：
```json
{
  "hostname": "raspberrypi",
  "kernel": "Linux 6.6.31+rpi-rpi-v8",
  "uptime_s": 86945,
  "total_mem_kb": 8181812,
  "free_mem_kb": 41752,
  "load_1m": "0.25",
  "load_5m": "0.18",
  "load_15m": "0.12"
}
```

### `shell_list_devices`

列出本地系统设备信息，包括：
- **网络接口**（`/sys/class/net`）：名称、MAC 地址、运行状态
- **块设备**（`/sys/block`）：名称、大小（扇区/字节）、型号、是否可移除
- **USB 设备**（`/sys/bus/usb/devices`）：供应商 ID、产品 ID、产品名、制造商

无参数。

### `shell_handle_command`

传递 JSON 格式的结构化请求。

| 参数 | 类型 | 必须 | 说明 |
|------|------|------|------|
| `request_json` | string | 是 | JSON 请求，如 `{"action":"exec", "command":"ls /"}` |

返回：JSON 字符串响应。

### 别名

以下别名指向相同的功能（注册失败不影响主工具）：

| 别名 | 对应主工具 |
|------|-----------|
| `exec` | `shell_exec` |
| `get_system_info` | `shell_get_system_info` |
| `list_devices` | `shell_list_devices` |
| `handle_command` | `shell_handle_command` |
| `pi.exec` | `shell_exec` |
| `pi.system_info` | `shell_get_system_info` |
| `pi.list_devices` | `shell_list_devices` |
| `pi.handle_command` | `shell_handle_command` |

## Examples

### 例 1：查看磁盘使用情况

```json
{
  "command": "df -h /"
}
```

返回：
```
Filesystem      Size  Used Avail Use% Mounted on
/dev/mmcblk0p2   29G   12G   16G  43% /
```

### 例 2：获取系统信息

```
shell_get_system_info
```

返回：
```json
{
  "hostname": "raspberrypi",
  "kernel": "Linux 6.6.31+rpi-rpi-v8",
  "uptime_s": 86945,
  "total_mem_kb": 8181812,
  "free_mem_kb": 41752,
}
```

### 例 3：列出 USB 设备

```
shell_list_devices
```

返回（部分）：
```json
[
  {
    "name": "eth0",
    "mac": "dc:a6:32:xx:xx:xx",
    "state": "up"
  },
  {
    "sysfs": "1-1",
    "idVendor": "8087",
    "product": "USB Bluetooth"
  }
]
```

### 例 4：超时演示

```json
{
  "command": "sleep 10 && echo done",
  "timeout_ms": 3000
}
```

返回（exit_code = -1，表示被超时 kill）：
```
[output before timeout appears here if any]
```

## Tips

- **仅在 Linux 平台可用**——MCU（T5AI、ESP32-S3）上 `shell_exec` 返回 `OPERATE_RET_NOT_SUPPORTED`，编译时排除。
- **命令通过 `/bin/sh -c` 执行**——支持管道、重定向、变量展开等 Shell 特性。
- **输出最大 64 KB**——超出部分截断，并设置 `truncated` 标记。
- **子进程不会被遗忘**——超时后发送 `SIGKILL`，然后 `waitpid` 回收，不会产生僵尸进程。
- **stdout 和 stderr 合并**——输出中不会区分标准输出和错误输出。
- **`unsafe` 参数无实际效果**——所有命令都允许执行（不像某些框架有白名单限制）。
- **发起 `exec` 前确认平台**：不确定设备是不是 Linux 时，先用 `shell_get_system_info` 确认。
