# Cron — 定时任务

让代理在设备上安排一次性（"at"）或周期性（"every"）定时任务，到期后自动向 IM 通道推送提醒。

> 这份文件既是给 LLM 读的能力说明，也可以原样写到运行时 `skills/` 目录（`/spiffs/skills/cron.md` 或 `/sdcard/skills/cron.md`），由 `skill_loader` 扫描后纳入 system prompt 摘要。

## When to use

- 用户要求"5 分钟后提醒我……"——先用 `get_current_time` 拿到当前绝对时间，然后计算目标时刻，调 `cron_add` 的 `at` 类型。
- 用户要求"每天早上 8 点叫我起床"——用 `cron_add` 的 `every` 类型，`interval_s = 86400`（24 小时），或精确计算下一个绝对时间后使用 `at` + `delete_after_run = false` 实现每日循环。
- 需要查询当前有哪些待执行任务——调 `cron_list`。
- 需要取消一个已设置的定时任务——调 `cron_remove`。

**不要**用它来：

- 做秒级周期性操作（< 30 s 间隔的服务循环层`cron_service` 有最小间隔限制，建议用 MCU 定时器）。
- 存持久化复杂状态——cron 仅保存 name / message / 触发时间。
- 在同一 cron job 里放多步动作——每个 `cron_add` 只承载一条 `message`；多步场景应让 LLM 自己通过 MCP 链式调用。

## How to use

调用工具：`cron_add`, `cron_list`, `cron_remove`, `get_current_time`。

### `get_current_time`

获取设备当前本地时间（已同步涂鸦云时区）。**每次要设相对时间（如"5 分钟后"）前，都先调这个**。

| 参数 | 类型 | 说明 |
|------|------|------|
| （无参数） | — | 返回当前本地时间和 UTC epoch |

返回示例：
```
Current time: 2026-07-11 14:30:00 UTC+8:00 (UTC epoch=1720693800)
```

### `cron_add`

添加一个定时任务。

| 参数 | 类型 | 必须 | 说明 |
|------|------|------|------|
| `name` | string | 是 | 任务描述名，如"关客厅灯""提醒喝水" |
| `schedule_type` | string | 是 | `"every"` 循环 或 `"at"` 一次性 |
| `message` | string | 是 | 到期推送的提醒内容。用简洁的事实陈述，不写对话语气 |
| `interval_s` | int | every 必填 | 循环间隔秒数 |
| `year`/`month`/`day` | int | at 推荐 | 绝对本地目标日期（省略时用当天日期填充） |
| `hour`/`minute`/`second` | int | at 推荐 | 绝对本地目标时间（`second` 可选，默认 0） |
| `at_epoch` | int | at 兼容 | Unix 时间戳（兼容旧调用者；新流程建议用 year/month/day/hour/minute） |
| `delete_after_run` | bool | 可选 | 触发后是否自动删除（at 默认 true, every 默认 false） |

响应示例（成功）：
```
OK: Added one-shot job '关窗帘' (id=crn_abc123), fires at epoch 1720694100 (2026-07-11 14:35:00 UTC+8:00). Will be deleted after firing. Verified in stored list.
```

**重要**：如果响应中**不包含** `Verified in stored list`，说明持久化写入失败，请用 `cron_list` 检查现有任务后重试。

### `cron_list`

列出所有已安排的定时任务。

| 参数 | 类型 | 说明 |
|------|------|------|
| （无参数） | — | 返回全部任务列表 |

返回示例（有任务时）：
```
Scheduled jobs (2):
  1. [crn_abc123] "关窗帘" - at 1720694100, enabled, last=0 (auto-delete)
  2. [crn_def456] "整点报时" - every 3600s, enabled, next=..., last=...
```

### `cron_remove`

按 ID 删除一个定时任务。

| 参数 | 类型 | 必须 | 说明 |
|------|------|------|------|
| `job_id` | string | 是 | `cron_list` 返回的任务 ID（如 `crn_abc123`） |

返回示例（成功）：
```
OK: Removed cron job crn_abc123
```

## Examples

### 例 1：查询当前时间（设相对定时的第一步）

```
get_current_time
```

返回：
```
Current time: 2026-07-11 14:30:00 UTC+8:00 (UTC epoch=1720693800)
```

### 例 2：5 分钟后提醒喝水

```json
{
  "name": "提醒喝水",
  "schedule_type": "at",
  "message": "该喝水了",
  "year": 2026,
  "month": 7,
  "day": 11,
  "hour": 14,
  "minute": 35
}
```

返回：
```
OK: Added one-shot job '提醒喝水' (id=crn_xyz789), fires at epoch 1720694100 (2026-07-11 14:35:00 UTC+8:00). Will be deleted after firing. Verified in stored list.
```

### 例 3：每 1 小时整点报时

```json
{
  "name": "整点报时",
  "schedule_type": "every",
  "message": "整点了",
  "interval_s": 3600
}
```

返回：
```
OK: Added recurring job '整点报时' (id=crn_rep123), runs every 3600 seconds. Next run at epoch 1720697400 (2026-07-11 15:30:00 UTC+8:00). Verified in stored list.
```

### 例 4：取消任务

先用 `cron_list` 拿到任务 ID：

```
Scheduled jobs (1):
  1. [crn_xyz789] "提醒喝水" - at 1720694100, enabled, last=0 (auto-delete)
```

再按 ID 删除：

```json
{
  "job_id": "crn_xyz789"
}
```

返回：
```
OK: Removed cron job crn_xyz789
```

### 例 5：错误——时间在过去

```json
{
  "name": "过时提醒",
  "schedule_type": "at",
  "message": "这条不会触发",
  "year": 2020,
  "month": 1,
  "day": 1,
  "hour": 0,
  "minute": 0
}
```

返回：
```
Error: at_epoch ... is in the past (now=...)
```

### 例 6：错误——缺少必填字段

```
{cron_add without name/schedule_type/message}
```

返回：
```
Error: missing required fields (name, schedule_type, message)
```

## Tips

- **设相对时间前先调 `get_current_time`**——这是最重要的一条规则。拿到当前时间后，算出未来的绝对目标时刻，然后传 `year/month/day/hour/minute` 给 `cron_add`。**绝对不要把 minute=5 当成"5 分钟后"**传进去。
- **不支持标准 cron 表达式**（如 `0 7 * * *`）。循环用 `every` + `interval_s`，一次性用 `at` + 绝对时间。
- **到期推送走 cron channel**——不会走 TTS 语音播报（避免夜间吵醒），仅推送到已连线的 IM 通道（飞书/Telegram/Discord 等）。如果要控制设备，message 中写明指令，LLM 会在 cron 触发后调用对应 MCP 工具执行。
- **任务持久化到 `cron.json` 文件**，设备重启后仍然保留。
- **时间精确到设备同步的涂鸦云时区**（`tal_time_get_time_zone_seconds()`），调用 `get_current_time` 可以看到当前时区标记。
- **最小检查间隔 10 秒**（`CLAW_CRON_CHECK_INTERVAL_MS`），秒级精度展示时建议说"大约 N 分钟后触发"。
