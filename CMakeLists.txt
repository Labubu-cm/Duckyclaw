##
# @file CMakeLists.txt
# @brief Build config for your_chat_bot
#
# Directory layout:
#   src/tuya_main.c        — App entry point
#   src/core/              — Core app logic (app_chat_bot.c)
#   src/hal/               — Hardware drivers (tftlcd, sht31, lcdfont)
#   src/display/simple/    — Minimal text-only display backend
#   src/display/display2/  — Full-featured LVGL WeChat-style display
#   src/display/custom_ui/ — Legacy custom UI (mutually exclusive with display2)
#   src/battery/           — Battery monitoring module
#/

# APP_PATH
set(APP_PATH ${CMAKE_CURRENT_LIST_DIR})

# APP_NAME
get_filename_component(APP_NAME ${APP_PATH} NAME)

# ---- Source files ----

# Root-level entry sources. Keep this explicit because older checkouts may
# still contain pre-migration driver/UI files directly under src/.
set(APP_SRCS
    ${APP_PATH}/src/tuya_main.c
    ${APP_PATH}/src/reset_netcfg.c
)

# Core app logic
aux_source_directory(${APP_PATH}/src/core CORE_SRCS)
list(APPEND APP_SRCS ${CORE_SRCS})

# Hardware abstraction layer (drivers)
aux_source_directory(${APP_PATH}/src/hal HAL_SRCS)

# When display2 is active, exclude the standalone TFTLCD driver.
# display2 uses the board-level SPI ST7789 driver via lv_vendor_init().
# tftlcd.c provides an alternative, independent LCD driver only needed
# by the simple display path — and pulls in ~237 KB of font data from
# lcdfont.h. Excluding it here saves both compile time and Flash.
if (CONFIG_ENABLE_CHAT_DISPLAY2 STREQUAL "y")
    list(REMOVE_ITEM HAL_SRCS "${APP_PATH}/src/hal/tftlcd.c")
endif()
list(APPEND APP_SRCS ${HAL_SRCS})

# Display — simple backend
aux_source_directory(${APP_PATH}/src/display/simple DISP_SIMPLE_SRCS)
list(APPEND APP_SRCS ${DISP_SIMPLE_SRCS})

# ---- DuckyHome: Smart home tools (Phase 1) ----
# References tool_smart_home.c from the DuckyClaw project root.
# Support both layouts used by this workspace:
#   DuckyClaw/TuyaOpen/apps/... (DuckyClaw is an ancestor), and
#   TuyaOpen/apps/...           (DuckyClaw is a sibling of TuyaOpen).
get_filename_component(DUCKYCLAW_PROJECT_ROOT "${APP_PATH}/../../../.." ABSOLUTE)
if(NOT EXISTS "${DUCKYCLAW_PROJECT_ROOT}/tools/tool_files.c")
    get_filename_component(DUCKYCLAW_PROJECT_ROOT "${APP_PATH}/../../../../DuckyClaw" ABSOLUTE)
endif()
if(NOT EXISTS "${DUCKYCLAW_PROJECT_ROOT}/tools/tool_files.c")
    message(FATAL_ERROR "DuckyClaw project root not found from ${APP_PATH}")
endif()
if(EXISTS "${DUCKYCLAW_PROJECT_ROOT}/tools/tool_smart_home.c")
    list(APPEND APP_SRCS "${DUCKYCLAW_PROJECT_ROOT}/tools/tool_smart_home.c")
endif()

# ---- DuckyClaw Agent Engine (Phase 2) ----
if(CONFIG_ENABLE_DUCKYCLAW_AGENT STREQUAL "y")
    aux_source_directory(${APP_PATH}/src/duckyclaw/agent DUCKYCLAW_AGENT_SRC)
    aux_source_directory(${APP_PATH}/src/duckyclaw/tools DUCKYCLAW_TOOLS_SRC)
    aux_source_directory(${APP_PATH}/src/duckyclaw DUCKYCLAW_ROOT_SRC)

    list(APPEND APP_SRCS
        ${DUCKYCLAW_AGENT_SRC}
        ${DUCKYCLAW_TOOLS_SRC}
        ${DUCKYCLAW_ROOT_SRC}
        ${DUCKYCLAW_PROJECT_ROOT}/tools/tool_files.c
        ${DUCKYCLAW_PROJECT_ROOT}/tools/tool_cron.c
        ${DUCKYCLAW_PROJECT_ROOT}/tools/tool_sensor.c
        ${DUCKYCLAW_PROJECT_ROOT}/tools/tool_weather.c
        ${DUCKYCLAW_PROJECT_ROOT}/memory/memory_manager.c
        ${DUCKYCLAW_PROJECT_ROOT}/skills/skill_loader.c
        ${DUCKYCLAW_PROJECT_ROOT}/cron_service/cron_service.c
        ${DUCKYCLAW_PROJECT_ROOT}/src/sys_bus.c
        ${DUCKYCLAW_PROJECT_ROOT}/src/app_im.c
        ${APP_PATH}/src/duckyclaw/im/ws_server_stub.c
        ${DUCKYCLAW_PROJECT_ROOT}/IM/im_utils.c
        ${DUCKYCLAW_PROJECT_ROOT}/IM/bus/message_bus.c
        ${DUCKYCLAW_PROJECT_ROOT}/IM/channels/telegram_bot.c
        ${DUCKYCLAW_PROJECT_ROOT}/IM/channels/discord_bot.c
        ${DUCKYCLAW_PROJECT_ROOT}/IM/channels/feishu_bot.c
        ${DUCKYCLAW_PROJECT_ROOT}/IM/channels/weixin_bot.c
        ${DUCKYCLAW_PROJECT_ROOT}/IM/channels/qqbot_channel.c
        ${DUCKYCLAW_PROJECT_ROOT}/IM/proxy/http_proxy.c
        ${DUCKYCLAW_PROJECT_ROOT}/IM/certs/tls_cert_bundle.c
        ${DUCKYCLAW_PROJECT_ROOT}/IM/certs/ca_bundle_mini.c
    )
endif()

# ---- Include paths ----
set(APP_INC
    ${APP_PATH}/include
    ${APP_PATH}/src
    ${APP_PATH}/src/core
    ${APP_PATH}/src/hal
    ${APP_PATH}/src/display
    ${APP_PATH}/src/display/simple
    ${DUCKYCLAW_PROJECT_ROOT}/tools
    ${DUCKYCLAW_PROJECT_ROOT}/include
    ${DUCKYCLAW_PROJECT_ROOT}/memory
    ${DUCKYCLAW_PROJECT_ROOT}/skills
    ${DUCKYCLAW_PROJECT_ROOT}/cron_service
    ${DUCKYCLAW_PROJECT_ROOT}/IM
    ${DUCKYCLAW_PROJECT_ROOT}/agent
)

if(CONFIG_ENABLE_DUCKYCLAW_AGENT STREQUAL "y")
    list(APPEND APP_INC
        ${APP_PATH}/src/duckyclaw
        ${APP_PATH}/src/duckyclaw/agent
        ${APP_PATH}/src/duckyclaw/tools
        ${APP_PATH}/src/duckyclaw/im
        ${DUCKYCLAW_PROJECT_ROOT}/gateway
    )
endif()

# display2 needs its include path when active
if (CONFIG_ENABLE_CHAT_DISPLAY2 STREQUAL "y")
    list(APPEND APP_INC ${APP_PATH}/src/display/display2)
endif()

########################################
# Target Configure
########################################
add_library(${EXAMPLE_LIB})

# Ensure ENABLE_CHAT_DISPLAY2 is defined as a C preprocessor macro
# (the SDK kconfiglib may not auto-generate defines for custom project Kconfig symbols)
if (CONFIG_ENABLE_CHAT_DISPLAY2 STREQUAL "y")
    target_compile_definitions(${EXAMPLE_LIB} PRIVATE ENABLE_CHAT_DISPLAY2=1)
endif()

if (CONFIG_ENABLE_DUCKYCLAW_AGENT STREQUAL "y")
    target_compile_definitions(${EXAMPLE_LIB} PRIVATE ENABLE_DUCKYCLAW_AGENT=1)
endif()

# Gesture recognition (MPU6050): exclude sources when not enabled to save Flash
if (CONFIG_ENABLE_GESTURE STREQUAL "y")
    target_compile_definitions(${EXAMPLE_LIB} PRIVATE ENABLE_GESTURE=1)
else()
    list(REMOVE_ITEM HAL_SRCS
        "${APP_PATH}/src/hal/gesture.c"
        "${APP_PATH}/src/hal/mpu6050.c"
    )
endif()

target_sources(${EXAMPLE_LIB}
    PRIVATE
        ${APP_SRCS}
    )

target_include_directories(${EXAMPLE_LIB}
    PRIVATE
        ${APP_INC}
    )

########################################
# Add subdirectory
########################################

if (CONFIG_ENABLE_BATTERY STREQUAL "y")
    add_subdirectory(${APP_PATH}/src/battery)
endif()

add_subdirectory(${APP_PATH}/../ai_components)

if (CONFIG_ENABLE_CHAT_DISPLAY2 STREQUAL "y")
    add_subdirectory(${APP_PATH}/src/display/display2)
elseif (CONFIG_ENABLE_COMP_AI_DISPLAY STREQUAL "y")
    add_subdirectory(${APP_PATH}/src/display/custom_ui)
endif()
