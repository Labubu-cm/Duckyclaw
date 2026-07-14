# File — 文件操作

让代理在设备本地文件系统上读写、编辑、搜索文件和目录——包括 `MEMORY.md`、`USER.md`、`SOUL.md` 等运行时配置文件。

> 这份文件既是给 LLM 读的能力说明，也可以原样写到运行时 `skills/` 目录（`/spiffs/skills/file.md` 或 `/sdcard/skills/file.md`），由 `skill_loader` 扫描后纳入 system prompt 摘要。

## When to use

- 需要读取配置文件或用户数据（如 `read_file /config/SOUL.md`）。
- 需要记录长期记忆、日记或偏好——用 `write_file` 写入 `/memory/MEMORY.md` 或 `/memory/YYYY-MM-DD.md`。
- 需要修改已有文件中的一小段内容——用 `edit_file` 做精确替换（只替换第一处匹配）。
- 需要查看目录下有哪些文件——用 `list_dir`。
- 不确定文件路径时——用 `find_path` 按文件名关键词搜索（大小写无关、子串匹配、递归）。

**不要**用它来：

- 读写二进制文件（如图片、音频）——当前工具以文本模式运行。
- 写入超 32 KB 的文件——有硬限制 `MAX_FILE_SIZE`，超过静默截断。
- 跨目录穿越——尝试 `../../` 等路径会被安全校验拒绝。

## How to use

调用工具：`read_file`, `write_file`, `edit_file`, `list_dir`, `find_path`。

所有文件路径必须是绝对路径，且必须以 `CLAW_FS_ROOT_PATH`（SPIFFS 上为 `/`，Linux 平台也以 `/` 开头）开头。路径穿越（`../`）会被拒绝。

### `read_file`

读取文件全部内容（最大 32 KB）。

| 参数 | 类型 | 必须 | 说明 |
|------|------|------|------|
| `path` | string | 是 | 文件绝对路径，如 `/memory/MEMORY.md` |

返回：文件全部文本内容。文件不存在时返回 `Error: file not found`。

### `write_file`

写入或覆盖文件。**不存在会创建**；存在则**完全覆盖**。

| 参数 | 类型 | 必须 | 说明 |
|------|------|------|------|
| `path` | string | 是 | 文件绝对路径 |
| `content` | string | 是 | 要写入的文本内容 |

返回（成功）：`OK: wrote N bytes`

### `edit_file`

在文件中**替换第一个匹配**的 `old_string` 为 `new_string`。只替换第一次出现。

| 参数 | 类型 | 必须 | 说明 |
|------|------|------|------|
| `path` | string | 是 | 文件绝对路径 |
| `old_string` | string | 是 | 要查找的原文（区分大小写） |
| `new_string` | string | 是 | 替换后的新文本 |

返回（成功）：`OK: edit done`

**注意**：`old_string` 必须完整匹配文件中某一段原文，包括空格和换行。如果 `old_string` 找不到则返回 `Error: old_string not found`。

### `list_dir`

列出目录下的文件和子目录名（**不递归**）。

| 参数 | 类型 | 必须 | 说明 |
|------|------|------|------|
| `prefix` | string | 否 | 目录路径（默认为根目录 `/`） |

返回：路径标题 + 每行一个条目：

```
Dir: /memory/
- MEMORY.md
- 2026-07-11.md
```

### `find_path`

按文件名关键词递归搜索整个文件系统（BFS，深度受限），返回所有匹配的完整路径。

| 参数 | 类型 | 必须 | 说明 |
|------|------|------|------|
| `name` | string | 是 | 搜索关键词（大小写不敏感，子串匹配，双向匹配） |

返回（成功）：
```
Found 2 matches for 'memory':
- /memory/MEMORY.md
- /memory/session/state.json
```

## Examples

### 例 1：读取 SOUL.md

```json
{
  "path": "/config/SOUL.md"
}
```

返回：
```
# SOUL.md
You are DuckyClaw...
...
```

### 例 2：写入用户偏好

```json
{
  "path": "/memory/MEMORY.md",
  "content": "# MEMORY.md\n\n## Preferences\n- 灯光偏好：暖色调（2700K）\n- 起床时间：07:30\n"
}
```

返回：
```
OK: wrote 75 bytes
```

### 例 3：编辑文件——替换偏好中一行

```json
{
  "path": "/memory/MEMORY.md",
  "old_string": "灯光偏好：暖色调（2700K）",
  "new_string": "灯光偏好：冷白色（6500K）"
}
```

返回：
```
OK: edit done
```

### 例 4：查看 memory 目录下的文件

```json
{
  "prefix": "/memory"
}
```

返回：
```
Dir: /memory/
- MEMORY.md
- 2026-07-10.md
- 2026-07-11.md
```

### 例 5：搜索文件名含"skill"的文件

```json
{
  "name": "skill"
}
```

返回：
```
Found 2 matches for 'skill':
- /skills/smart-home.md
- /skills/lua_gpio.md
```

### 例 6：错误——路径穿越被拒绝

```json
{
  "path": "/../../etc/passwd"
}
```

返回：
```
Error: invalid path, must start with /
```

### 例 7：错误——文件不存在

```json
{
  "path": "/nonexistent/file.txt"
}
```

返回：
```
Error: file not found
```

## Tips

- **文件系统类型取决于板型**——T5AI 使用 SPIFFS（Flash 模拟），Raspberry Pi 使用 ext4；路径规则由 `CLAW_FS_ROOT_PATH` 编译选项控制。
- **写文件前建议先读**——用 `read_file` 了解现有内容，再用 `edit_file` 做精准修改，比整体覆盖更安全。
- **memory 路径规范**：长期记忆 → `/memory/MEMORY.md`；每日日记 → `/memory/YYYY-MM-DD.md`；system prompt 层 → `/config/SOUL.md`、`/config/USER.md`；技能 → `/skills/` 下。
- **`write_file` 会创建中间目录吗？**——不会。如果父目录不存在，写入会失败返回 `Error: open file failed`。
- **搜索有最大队列深度**（24 个目录）、结果缓冲区 2 KB，非常深的大目录树可能返回不完整结果。
