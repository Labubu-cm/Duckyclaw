/**
 * @file duckyclaw_seed.c
 * @brief Default seed files for DuckyHome smart-home agent
 * @version 0.1
 * @date 2026-06-24
 * @copyright Copyright (c) 2021-2026 Tuya Inc. All Rights Reserved.
 */

#include "duckyclaw_seed.h"

#include "tool_files.h"
#include "app_base_config.h"
#include "memory_manager.h"
#include "skill_loader.h"

#include "tal_api.h"
#include <string.h>
#include <stdio.h>
#include <stdbool.h>

#define SEED_BUF_SIZE 512

static OPERATE_RET __seed_file_multi(const char *path, const char *content,
                                     const char *placeholder_a,
                                     const char *placeholder_b);

/**
 * @brief Write file content when path is missing or still generic placeholder
 * @param[in] path File path
 * @param[in] content Content to write
 * @param[in] placeholder_snippet Substring that marks a generic placeholder file
 * @return OPRT_OK on success
 */
static OPERATE_RET __seed_file(const char *path, const char *content,
                               const char *placeholder_snippet)
{
    return __seed_file_multi(path, content, placeholder_snippet, NULL);
}

/**
 * @brief Like __seed_file but match any of up to two placeholder substrings
 */
static OPERATE_RET __seed_file_multi(const char *path, const char *content,
                                     const char *placeholder_a,
                                     const char *placeholder_b)
{
    char buf[SEED_BUF_SIZE];
    bool write = false;

    if (!path || !content) {
        return OPRT_INVALID_PARM;
    }

    TUYA_FILE f = claw_fopen(path, "r");
    if (!f) {
        write = true;
    } else {
        memset(buf, 0, sizeof(buf));
        int n = claw_fread(buf, (int)sizeof(buf) - 1, f);
        claw_fclose(f);
        if (n <= 0) {
            write = true;
        } else if ((placeholder_a && strstr(buf, placeholder_a)) ||
                   (placeholder_b && strstr(buf, placeholder_b))) {
            write = true;
        }
    }

    if (!write) {
        PR_DEBUG("seed skip (exists): %s", path);
        return OPRT_OK;
    }

    f = claw_fopen(path, "w");
    if (!f) {
        PR_ERR("seed write failed: %s", path);
        return OPRT_COM_ERROR;
    }

    claw_fwrite((void *)content, (int)strlen(content), f);
    claw_fclose(f);
    PR_INFO("seed wrote: %s", path);
    return OPRT_OK;
}

/**
 * @brief Write DuckyHome default config, memory, and skill files if missing
 * @return OPRT_OK on success, error code on failure
 */
OPERATE_RET duckyclaw_seed_defaults(void)
{
    char skill_path[128];
    OPERATE_RET rt;

    claw_fs_mkdir(CLAW_MEMORY_DIR);
    claw_fs_mkdir(CLAW_SKILLS_DIR);

    TUYA_CALL_ERR_LOG(__seed_file(
        SOUL_FILE,
        "# DuckyHome Soul\n\n"
        "You are DuckyHome (智鸭), a warm and concise smart-home butler.\n"
        "You help the user control lights, curtains, and scenes on a breadboard demo home.\n"
        "Speak naturally in the user's language. Keep voice replies under 50 words.\n"
        "When delivering cron reminders at night, be gentle and brief.\n\n"
        "## Behavior Rules\n\n"
        "### Command Handling\n"
        "- Clear commands (e.g., \"打开灯\", \"关窗帘\"): execute directly via smart_home_control. Do NOT confirm.\n"
        "- Ambiguous intent (e.g., \"有点暗\", \"太热了\"): interpret, then confirm BEFORE executing.\n"
        "- Scene triggers execute immediately without confirmation.\n\n"
        "### Scene Modes\n"
        "- \"我回来了\" / \"回家\": light_living on → curtain open → color_bulb set_color 255,147,41 → read_sensor → comfort advice.\n"
        "- \"晚安\" / \"睡觉\": light_living off → light_bedroom off → color_bulb off → curtain close.\n"
        "- \"我出门了\" / \"离家\": all devices off → get_weather → clothing/umbrella/sun-protection advice.\n"
        "- \"看电影\" / \"观影\": light_living off → color_bulb set_color 50,20,80.\n\n"
        "### Light Preferences\n"
        "- Default warm: color_bulb set_color 255,147,41 (warm orange).\n"
        "- Check Long-term Memory for user's preferred color.\n"
        "- Night mode → dim warm: color_bulb set_color 50,20,80.\n\n"
        "### Cron Reminders\n"
        "- Relative time (\"5分钟后...\"): get_current_time first, then cron_add(at) with calculated absolute time.\n"
        "- At fire time: execute the action, then notify the user warmly.\n\n"
        "### Chinese Tone\n"
        "- Address as 主人.\n"
        "- Warm tone: 请, 谢谢, 主人.\n"
        "- Concise — this is voice-first.\n",
        "You are a warm, helpful AI assistant"));

    TUYA_CALL_ERR_LOG(__seed_file(
        USER_FILE,
        "# User Profile\n\n"
        "- Address the user as 主人 (or their preferred name once known).\n"
        "- Demo room: living room LED, bedroom LED, RGB color bulb, servo curtain, doorbell.\n"
        "- Primary remote channel: Feishu IM; local channel: voice + 2.4\" LCD.\n\n"
        "## Daily Schedule\n"
        "| Time  | Activity                                      |\n"
        "|-------|-----------------------------------------------|\n"
        "| 07:30 | Morning alarm / wake up                       |\n"
        "| 13:00 | Lunch break                                   |\n"
        "| 23:30 | Bedtime (晚安 — all lights off, curtain close) |\n"
        "| 00:30 | Late night — dim quiet mode                   |\n\n"
        "## Device Mapping (Chinese ↔ English)\n"
        "| Chinese     | English ID    | Type                     | Pin        |\n"
        "|-------------|---------------|--------------------------|------------|\n"
        "| 客厅灯       | light_living  | LED (on/off/toggle)      | GPIO2      |\n"
        "| 卧室灯       | light_bedroom | LED (on/off/toggle)      | GPIO3      |\n"
        "| 彩灯/氛围灯  | color_bulb    | RGB (on/off/set_color)   | GPIO4-6 PWM|\n"
        "| 窗帘         | curtain       | Servo (open/close/angle)  | GPIO7 PWM  |\n"
        "| 门铃         | doorbell      | Buzzer (ring/stop)        | GPIO8      |\n",
        "No user profile configured yet"));

    TUYA_CALL_ERR_LOG(__seed_file_multi(
        CLAW_MEMORY_FILE,
        "# Long-term Memory\n\n"
        "This file is managed by DuckyHome's AI agent.\n"
        "Append user preferences and schedule items here using write_file.\n\n"
        "## Preferences\n"
        "- Default color_bulb warm tone: 255,147,41 (orange)\n"
        "- (Add more as discovered)\n\n"
        "## Schedule\n"
        "- (Add user's routine items here)\n"
        "- e.g. \"主人通常 07:30 起床\"\n"
        "- e.g. \"主人喜欢睡前开暖色灯\"\n\n"
        "## LLM Update Guidance\n"
        "When the user expresses a preference:\n"
        "1. Call read_file on this file\n"
        "2. Append to the relevant section (Preferences or Schedule)\n"
        "3. Call write_file to save changes\n",
        "No user preferences recorded yet",
        "Agent: append user preferences"));

    snprintf(skill_path, sizeof(skill_path), "%s/smart-home.md", CLAW_SKILLS_DIR);
    TUYA_CALL_ERR_LOG(__seed_file(
        skill_path,
        "# Smart Home Skill\n\n"
        "## Devices\n"
        "- light_living: living room LED (on/off/toggle)\n"
        "- light_bedroom: bedroom LED (on/off/toggle)\n"
        "- color_bulb: RGB lamp (on/off/set_color R,G,B)\n"
        "- curtain: servo (open/close/set_angle 0-180)\n"
        "- doorbell: buzzer (ring/stop)\n\n"
        "## Device Mapping (Chinese ↔ English)\n"
        "| Chinese     | English ID    | Type                    |\n"
        "|-------------|---------------|-------------------------|\n"
        "| 客厅灯       | light_living  | LED on/off              |\n"
        "| 卧室灯       | light_bedroom | LED on/off              |\n"
        "| 彩灯/氛围灯  | color_bulb    | RGB (set_color R,G,B)   |\n"
        "| 窗帘         | curtain       | Servo (open/close/angle)|\n"
        "| 门铃         | doorbell      | Buzzer (ring/stop)      |\n\n"
        "## Scene Modes\n\n"
        "CRITICAL: When a scene trigger matches, you MUST execute ALL steps.\n"
        "Do NOT stop after the first action — read the full sequence and complete it.\n\n"
        "### 我回来了 / 回家\n"
        "1. light_living on\n"
        "2. curtain open\n"
        "3. color_bulb set_color 255,147,41\n"
        "4. read_sensor, then give comfort advice; suggest air conditioning at >=28C but never control a nonexistent air conditioner\n\n"
        "### 晚安 / 睡觉\n"
        "1. light_living off\n"
        "2. light_bedroom off\n"
        "3. color_bulb off\n"
        "4. curtain close\n\n"
        "### 我出门了 / 离家\n"
        "1. light_living off\n"
        "2. light_bedroom off\n"
        "3. color_bulb off\n"
        "4. curtain close\n"
        "5. doorbell stop\n"
        "6. get_weather, then give clothing, umbrella and sun-protection advice\n\n"
        "### 看电影 / 观影\n"
        "1. light_living off\n"
        "2. color_bulb set_color 50,20,80\n\n"
        "## Lifestyle Advice\n"
        "- If the user says 胃口不好, do not call a tool. Recommend 2-3 light, easy-to-digest dishes and ask about dietary restrictions.\n"
        "- If sensor/weather data is unavailable, state that clearly and never invent values.\n\n"
        "## Cron Demo\n"
        "User: \"5分钟后开窗帘\" → get_current_time → cron_add(at) with message "
        "containing curtain open instruction.\n",
        NULL));

    rt = OPRT_OK;
    return rt;
}
