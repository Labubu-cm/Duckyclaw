# Weather — 天气查询

让代理获取设备所在位置的室外天气状况——温度、体感温度、湿度、气压、紫外线指数。数据来自涂鸦云缓存，零延迟响应。

> 这份文件既是给 LLM 读的能力说明，也可以原样写到运行时 `skills/` 目录（`/spiffs/skills/weather.md` 或 `/sdcard/skills/weather.md`），由 `skill_loader` 扫描后纳入 system prompt 摘要。

## When to use

- 用户问室外天气——"今天天气怎么样？""外面热吗？""需要带伞吗？""出门穿什么？"
- 需要与天气条件联动的场景——"出门前查天气，如果下雨建议带伞"。
- 需要简单温度指导——"今天最高多少度？" 查看返回的 temperature 字段。

**不要**用它来：

- 查询室内温湿度——室内环境请用 `read_sensor` 工具直接读 SHT31。
- 获取天气预报（明天/后天的天气）——当前工具仅返回**当前**天气状况。
- 获取分钟级精确位置——位置由涂鸦云基于设备 IP/配置决定，不可由用户指定。

## How to use

调用工具：`get_weather`

### `get_weather`

获取设备位置的当前室外天气。

| 参数 | 类型 | 说明 |
|------|------|------|
| （无参数） | — | 返回缓存的天气数据字符串 |

返回格式：`Weather: Sunny | Temperature: 26°C (feels 28°C) | Humidity: 55% | Pressure: 1013 mbar | UV: 5`

**数据来源**：涂鸦云每 30 分钟自动拉取一次最新天气数据并缓存到设备内存。`get_weather` 读取这个缓存，不发起网络请求。

**天气代码映射表**（部分常用值）：

| 返回文字 | 对应情形 |
|----------|---------|
| `Sunny` / `Clear` | 晴天 |
| `Mostly Clear` | 大部晴朗 |
| `Partly Cloudy` | 多云间晴 |
| `Cloudy` / `Overcast` | 阴天 |
| `Fog` / `Haze` | 雾/霾 |
| `Light Rain` ~ `Extreme Rainstorm` | 各种强度降雨 |
| `Shower` / `Heavy Shower` | 阵雨/强阵雨 |
| `Thunderstorm` / `Thundershower` | 雷暴/雷阵雨 |
| `Snow` / `Heavy Snow` / `Blizzard` | 降雪/暴雪 |
| `Sandstorm` / `Dust` | 沙尘 |

完整支持 50+ 种天气代码（请参考涂鸦云天气代码定义 `tuya_weather.h`）。

## Examples

### 例 1：查询天气

```
get_weather
```

返回：
```
Weather: Sunny | Temperature: 26°C (feels 28°C) | Humidity: 55% | Pressure: 1013 mbar | UV: 5
```

### 例 2：下雨天气

```
get_weather
```

返回：
```
Weather: Light Rain | Temperature: 18°C (feels 16°C) | Humidity: 82% | Pressure: 1005 mbar | UV: 1
```

### 例 3：数据尚未就绪

设备刚启动，云端还未完成首次天气拉取时：

```
get_weather
```

返回：
```
Weather data not available yet. The device is still waiting for the first cloud fetch (occurs after time sync, up to 30 minutes after boot).
```

### 例 4：组合使用——出门建议

Agent 思考流程：
1. 用户说"我出门了"
2. `smart_home_control` 关闭所有设备
3. `get_weather` 查天气
4. 如果天气含 `Rain`/`Thunder` 关键词 → "外面正在下雨，记得带伞 🌂"
5. 如果温度 < 10°C → "外面只有 8°C，建议穿厚外套 🧥"
6. 如果 UV > 7 → "紫外线指数 8，很高，建议涂防晒 🧴"

## Tips

- **零网络延迟**——数据缓存在设备 RAM 中，每次 `get_weather` 调用都是即时的，不发起网络请求。
- **数据刷新间隔**：涂鸦云每 30 分钟自动更新缓存。如果用户问"刚刚下雨现在停了吗"，缓存可能最多有 30 分钟延迟。
- **设备位置取决于涂鸦云配置**，不可通过此工具修改。位置通常在设备激活时基于 IP 或手动配置确定。
- **温度取整数值**（°C），体感温度也是整数。需要更高精度请用 `read_sensor`。
- **`UV` 是紫外线指数**（0–11+ 范围，0=低，11+=极高），可以帮助用户判断是否需要防晒措施。
- **`Pressure` 单位为毫巴（mbar）**，约等于百帕（hPa）。标准海平面气压约 1013 mbar。
- **初始化时序**：天气数据在设备时间同步后才首次拉取，最多需要启动后 30 分钟。期间调用 `get_weather` 返回友好的"未就绪"提示，不是错误。
