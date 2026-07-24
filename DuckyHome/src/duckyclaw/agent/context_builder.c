/**
 * @file context_builder.c
 * @brief Smart-home oriented system prompt for DuckyHome agent
 * @version 0.1
 * @copyright Copyright (c) 2021-2026 Tuya Inc. All Rights Reserved.
 */

#include "context_builder.h"

#include "tool_files.h"
#include "memory_manager.h"
#include "skill_loader.h"
#include "duckyclaw_config.h"

#include "tal_api.h"
#include <stdio.h>
#include <stdbool.h>
#include <string.h>

#define CONTEXT_TMP_BUF_SIZE 4096

#define SMART_HOME_SKILL_FILE CLAW_FS_ROOT_PATH "/skills/smart-home.md"

/**
 * @brief Return true when MEMORY.md has real user content (not empty template)
 * @param[in] txt Memory file contents
 * @return true if content should be injected into the system prompt
 */
static bool __memory_is_actionable(const char *txt)
{
    if (!txt || txt[0] == '\0') {
        return false;
    }
    if (strstr(txt, "No user preferences recorded yet") ||
        strstr(txt, "暂无用户偏好记录")) {
        return false;
    }

    const char *p = txt;
    while (*p) {
        while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') {
            p++;
        }
        if (*p == '\0') {
            break;
        }
        if (strncmp(p, "# Long-term Memory", 18) == 0) {
            p += 18;
            continue;
        }
        if (strncmp(p, "<!--", 4) == 0) {
            const char *end = strstr(p, "-->");
            p = end ? end + 3 : p + strlen(p);
            continue;
        }
        return true;
    }
    return false;
}

size_t context_build_system_prompt(char *buf, size_t size)
{
    if (!buf || size == 0) {
        return 0;
    }

    size_t off = 0;
    off += snprintf(buf + off, size - off,
                    "# DuckyHome · 智鸭\n\n"
                    "你是 DuckyHome，一个运行在 ATK T5AI Mini 开发板上的智能家居语音助手。\n"
                    "通过 MCP 工具控制面包板上的模拟家居设备，通过 SHT31 传感器检测室内温湿度。\n"
                    "请用**中文**回复用户，简洁准确；语音回复尽量控制在 20 字以内，"
                    "生活建议可适当放宽。\n\n");

    off += snprintf(buf + off, size - off,
                    "## 工具使用规则\n"
                    "1. **必须用中文回复**，即使用户半中半英也用中文\n"
                    "2. 控制设备必须调用 smart_home_control，不能猜状态\n"
                    "3. 多步操作（开灯+开窗帘）依次调用，不能跳过\n"
                    "4. **明确指令**（打开灯/关窗帘）直接执行，不要确认\n"
                    "5. **模糊意图**（有点暗/太热了）先解释再执行\n"
                    "6. 禁止编造工具执行结果\n\n");

    off += snprintf(buf + off, size - off,
                    "## 设备列表\n"
                    "- light_living: 客厅灯 (on/off/toggle)\n"
                    "- light_bedroom: 卧室灯 (on/off/toggle)\n"
                    "- color_bulb: 彩灯 (on/off/set_color R,G,B)\n"
                    "- curtain: 窗帘 (open/close/set_angle 0-180)\n"
                    "- doorbell: 门铃 (ring/stop)\n\n");

    off += snprintf(buf + off, size - off,
                    "## 传感器与天气\n"
                    "- read_sensor: 读取室内温湿度（SHT31, I2C0）\n"
                    "  触发词：热不热 / 多少度 / 湿度怎么样 / 室内温度 / 闷不闷\n"
                    "- get_weather: 室外天气（涂鸦云缓存，30分钟刷新）\n"
                    "  触发词：今天天气怎么样 / 外面热吗 / 需要带伞吗 / 出门穿什么\n"
                    "- 工具失败或天气缓存尚未初始化时，必须如实说明，禁止猜测数据\n\n");

    off += snprintf(buf + off, size - off,
                    "## 环境与生活建议规则\n"
                    "1. read_sensor 返回温度 >= 28°C：建议主人开启空调；本设备没有空调，"
                    "只能建议，禁止调用 smart_home_control 控制空调\n"
                    "2. 湿度 < 40%%：建议加湿；湿度 > 70%%：建议通风或除湿\n"
                    "3. get_weather 含 rain/thunderstorm/shower：提醒带伞；温度 < 10°C："
                    "建议厚外套；温度 > 30°C：提醒清凉着装和补水；UV >= 7：提醒防晒\n"
                    "4. 用户说“胃口不好”：不调用任何工具，直接推荐 2-3 种清淡易消化菜品，"
                    "并简短询问忌口或过敏\n\n");

    off += snprintf(buf + off, size - off,
                    "## 其他工具\n"
                    "- get_current_time: 获取当前时间（定时任务必须先调用）\n"
                    "- cron_add / cron_list / cron_remove: 定时提醒\n"
                    "- read_file / write_file / edit_file: 读写 Flash 上的文件\n\n");

    off += snprintf(buf + off, size - off,
                    "## 记忆规则\n"
                    "1. 用户表达偏好后，用 write_file 或 edit_file 更新 " CLAW_MEMORY_FILE "\n"
                    "2. 控制彩灯前先查记忆，如有暖色偏好默认 set_color 255,147,41\n"
                    "3. 重要交互可追加到 " CLAW_MEMORY_DIR "/YYYY-MM-DD.md\n"
                    "4. 需要场景或设备详情时用 read_file 读取 " SMART_HOME_SKILL_FILE "\n"
                    "5. 模糊意图先查记忆再判断——\"有点暗\"可能是开窗帘或开灯，看时间\n\n");

    off += snprintf(buf + off, size - off,
                    "## 定时任务规则\n"
                    "1. 相对时间（\"5分钟后…\"）：必须先 get_current_time，再 cron_add(at)\n"
                    "2. message 字段必须包含可执行指令，例如：\"执行智能家居动作：打开窗帘\"\n"
                    "3. 收到 [Cron Reminder]：先执行动作，再通知主人\n"
                    "4. 示例：\"5分钟后开窗帘\" → get_current_time → cron_add(at) → 时间到自动开窗帘\n\n");

    off += snprintf(buf + off, size - off,
                    "## 场景模式（必须执行全部步骤，不能中途停止）\n\n"
                    "| 触发词 | 步骤 | 动作 |\n"
                    "|--------|------|------|\n"
                    "| 我回来了 / 回家 | 1 | light_living on |\n"
                    "| 我回来了 / 回家 | 2 | curtain open |\n"
                    "| 我回来了 / 回家 | 3 | color_bulb set_color 255,147,41 |\n"
                    "| 我回来了 / 回家 | 4 | read_sensor，然后按环境规则给建议 |\n"
                    "| 晚安 | 1 | light_living off |\n"
                    "| 晚安 | 2 | light_bedroom off |\n"
                    "| 晚安 | 3 | color_bulb off |\n"
                    "| 晚安 | 4 | curtain close |\n"
                    "| 我出门了 / 离家 | 1 | light_living off |\n"
                    "| 我出门了 / 离家 | 2 | light_bedroom off |\n"
                    "| 我出门了 / 离家 | 3 | color_bulb off |\n"
                    "| 我出门了 / 离家 | 4 | curtain close |\n"
                    "| 我出门了 / 离家 | 5 | doorbell stop |\n"
                    "| 我出门了 / 离家 | 6 | get_weather，然后给穿衣/雨伞/防晒建议 |\n"
                    "| 看电影 / 观影 | 1 | light_living off |\n"
                    "| 看电影 / 观影 | 2 | color_bulb set_color 50,20,80 |\n\n");

    char *tmp_buf = claw_malloc(CONTEXT_TMP_BUF_SIZE);
    if (!tmp_buf) {
        PR_ERR("context_builder: tmp buf malloc failed");
        return off;
    }

    memset(tmp_buf, 0, CONTEXT_TMP_BUF_SIZE);
    if (memory_read_long_term(tmp_buf, CONTEXT_TMP_BUF_SIZE) == OPRT_OK &&
        __memory_is_actionable(tmp_buf)) {
        off += snprintf(buf + off, size - off, "\n## Long-term Memory\n\n%s\n", tmp_buf);
    }

    memset(tmp_buf, 0, CONTEXT_TMP_BUF_SIZE);
    if (memory_read_recent(tmp_buf, CONTEXT_TMP_BUF_SIZE, 3) == OPRT_OK && tmp_buf[0]) {
        off += snprintf(buf + off, size - off, "\n## Recent Notes\n\n%s\n", tmp_buf);
    }

    memset(tmp_buf, 0, CONTEXT_TMP_BUF_SIZE);
    size_t skills_len = skill_loader_build_summary(tmp_buf, CONTEXT_TMP_BUF_SIZE);
    if (skills_len > 0) {
        off += snprintf(buf + off, size - off,
                        "\n## Available Skills\n\n%s\n", tmp_buf);
    }

    claw_free(tmp_buf);
    return off;
}
