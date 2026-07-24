/**
 * @file role_wakeup_uart.c
 * @brief Select an AI role and start listening from a three-byte UART frame.
 *
 * UART2 uses P30 as RX and P31 as TX at 9600 8N1. Supported frames:
 *   A0 01 00 - 贾维斯 (DIY_JWS_FRRP2AISFLS0)
 *   A0 01 01 - 灵犀 (SYS_GGZT_EKGXOK3PHSLC)
 */

#include "role_wakeup_uart.h"

#include "tal_api.h"
#include "tal_uart.h"
#include "tkl_pinmux.h"

#include "ai_mode_wakeup.h"
#include "agent_loop.h"
#include "ai_agent.h"

#define ROLE_UART_PORT              TUYA_UART_NUM_2
#define ROLE_UART_RX_PIN            30
#define ROLE_UART_TX_PIN            31
#define ROLE_UART_BAUDRATE          9600
#define ROLE_UART_RX_BUFFER_SIZE    256
#define ROLE_UART_READ_BUFFER_SIZE  64
#define ROLE_COMMAND_QUEUE_DEPTH    2
#define ROLE_COMMAND_DEBOUNCE_MS    1000
#define ROLE_SWITCH_RETRY_DELAY_MS  300

typedef enum {
    ROLE_PARSE_WAIT_HEADER = 0,
    ROLE_PARSE_WAIT_TYPE,
    ROLE_PARSE_WAIT_ROLE,
} ROLE_PARSE_STATE_E;

typedef struct {
    uint8_t command;
    const char *name;
    const char *role_id;
} ROLE_WAKEUP_MAP_T;

static const ROLE_WAKEUP_MAP_T s_role_map[] = {
    {0x00, "家维斯", "DIY_JWS_FRRP2AISFLS0"},
    {0x01, "灵犀",   "SYS_XLYS_EKGXLBZPEPZ4"},
};

static QUEUE_HANDLE s_role_queue = NULL;
static THREAD_HANDLE s_role_rx_thread = NULL;
static THREAD_HANDLE s_role_worker_thread = NULL;
static bool s_role_uart_initialized = false;
static bool s_role_service_started = false;

static const ROLE_WAKEUP_MAP_T *__find_role(uint8_t command)
{
    uint32_t i;

    for (i = 0; i < sizeof(s_role_map) / sizeof(s_role_map[0]); i++) {
        if (s_role_map[i].command == command) {
            return &s_role_map[i];
        }
    }

    return NULL;
}

static void __submit_role_command(uint8_t command)
{
    static uint8_t s_last_command = 0xFF;
    static uint32_t s_last_command_ms = 0;
    uint32_t now_ms = tal_system_get_millisecond();
    const ROLE_WAKEUP_MAP_T *role = __find_role(command);

    if (role == NULL) {
        PR_WARN("[ROLE_WAKE] invalid command=A0 01 %02X", command);
        return;
    }

    if ((command == s_last_command) &&
        ((uint32_t)(now_ms - s_last_command_ms) < ROLE_COMMAND_DEBOUNCE_MS)) {
        PR_DEBUG("[ROLE_WAKE] duplicate command ignored: 0x%02X", command);
        return;
    }

    if (tal_queue_post(s_role_queue, &command, 0) != OPRT_OK) {
        PR_WARN("[ROLE_WAKE] command queue full: 0x%02X", command);
        return;
    }

    s_last_command = command;
    s_last_command_ms = now_ms;
    PR_NOTICE("[ROLE_WAKE] rx=A0 01 %02X role=%s", command, role->name);
}

static void __parse_uart_byte(uint8_t byte)
{
    static ROLE_PARSE_STATE_E s_state = ROLE_PARSE_WAIT_HEADER;

    switch (s_state) {
        case ROLE_PARSE_WAIT_HEADER:
            if (byte == 0xA0) {
                s_state = ROLE_PARSE_WAIT_TYPE;
            }
            break;

        case ROLE_PARSE_WAIT_TYPE:
            if (byte == 0x01) {
                s_state = ROLE_PARSE_WAIT_ROLE;
            } else if (byte != 0xA0) {
                s_state = ROLE_PARSE_WAIT_HEADER;
            }
            break;

        case ROLE_PARSE_WAIT_ROLE:
            if ((byte == 0x00) || (byte == 0x01)) {
                __submit_role_command(byte);
                s_state = ROLE_PARSE_WAIT_HEADER;
            } else if (byte == 0xA0) {
                s_state = ROLE_PARSE_WAIT_TYPE;
            } else {
                s_state = ROLE_PARSE_WAIT_HEADER;
            }
            break;

        default:
            s_state = ROLE_PARSE_WAIT_HEADER;
            break;
    }
}

static void __role_uart_rx_task(void *arg)
{
    uint8_t read_buffer[ROLE_UART_READ_BUFFER_SIZE];
    int read_len;
    int i;

    (void)arg;

    for (;;) {
        if (tal_uart_get_rx_data_size(ROLE_UART_PORT) < 1) {
            tal_system_sleep(10);
            continue;
        }

        read_len = tal_uart_read(ROLE_UART_PORT, read_buffer, sizeof(read_buffer));
        if (read_len <= 0) {
            tal_system_sleep(10);
            continue;
        }

        PR_HEXDUMP_DEBUG("[ROLE_WAKE] UART2 RX", read_buffer, read_len);
        for (i = 0; i < read_len; i++) {
            __parse_uart_byte(read_buffer[i]);
        }
    }
}

static void __role_worker_task(void *arg)
{
    uint8_t command;
    OPERATE_RET rt;
    const ROLE_WAKEUP_MAP_T *role;

    (void)arg;

    for (;;) {
        if (tal_queue_fetch(s_role_queue, &command, QUEUE_WAIT_FOREVER) != OPRT_OK) {
            continue;
        }

        role = __find_role(command);
        if (role == NULL) {
            continue;
        }

        /* Design: cancel any in-progress chat turn first */
        agent_loop_cancel_current_turn();

        PR_NOTICE("[ROLE_WAKE] switching role=%s", role->name);

        /* Design: use ai_agent_role_switch() via the existing cloud API */
        rt = ai_agent_role_switch((char *)role->role_id);
        if (rt != OPRT_OK) {
            PR_WARN("[ROLE_WAKE] role switch retry: role=%s, err=%d", role->name, rt);
            tal_system_sleep(ROLE_SWITCH_RETRY_DELAY_MS);
            rt = ai_agent_role_switch((char *)role->role_id);
        }

        /* Design: after retry fails, do NOT enter listen mode */
        if (rt != OPRT_OK) {
            PR_ERR("[ROLE_WAKE] role switch failed role=%s rt=%d", role->name, rt);
            continue;
        }

        PR_NOTICE("[ROLE_WAKE] switch OK role=%s", role->name);

        /* Enter listen mode */
        rt = ai_mode_wakeup_external_trigger();
        if (rt != OPRT_OK) {
            PR_ERR("[ROLE_WAKE] wake trigger failed role=%s rt=%d", role->name, rt);
            continue;
        }

        PR_NOTICE("[ROLE_WAKE] listen started role=%s", role->name);
    }
}

static OPERATE_RET __role_uart_open(void)
{
    OPERATE_RET rt = OPRT_OK;
    TAL_UART_CFG_T cfg = {0};

    if (s_role_uart_initialized) {
        return OPRT_OK;
    }

    tkl_io_pinmux_config((TUYA_PIN_NAME_E)ROLE_UART_RX_PIN, TUYA_UART2_RX);
    tkl_io_pinmux_config((TUYA_PIN_NAME_E)ROLE_UART_TX_PIN, TUYA_UART2_TX);

    cfg.base_cfg.baudrate = ROLE_UART_BAUDRATE;
    cfg.base_cfg.databits = TUYA_UART_DATA_LEN_8BIT;
    cfg.base_cfg.stopbits = TUYA_UART_STOP_LEN_1BIT;
    cfg.base_cfg.parity = TUYA_UART_PARITY_TYPE_NONE;
    cfg.rx_buffer_size = ROLE_UART_RX_BUFFER_SIZE;
    cfg.open_mode = O_BLOCK;

    TUYA_CALL_ERR_RETURN(tal_uart_init(ROLE_UART_PORT, &cfg));
    s_role_uart_initialized = true;

    return OPRT_OK;
}

static OPERATE_RET __role_wakeup_start(void *data)
{
    OPERATE_RET rt;
    THREAD_CFG_T worker_cfg = {0};
    THREAD_CFG_T rx_cfg = {0};

    (void)data;

    if (s_role_service_started) {
        return OPRT_OK;
    }

    if (s_role_queue == NULL) {
        TUYA_CALL_ERR_RETURN(tal_queue_create_init(&s_role_queue, sizeof(uint8_t),
                                                   ROLE_COMMAND_QUEUE_DEPTH));
    }

    TUYA_CALL_ERR_RETURN(__role_uart_open());

    worker_cfg.stackDepth = 8192;
    worker_cfg.priority = THREAD_PRIO_2;
    worker_cfg.thrdname = "role_worker";
    rt = tal_thread_create_and_start(&s_role_worker_thread, NULL, NULL,
                                     __role_worker_task, NULL, &worker_cfg);
    if (rt != OPRT_OK) {
        PR_ERR("[ROLE_WAKE] worker create failed: %d", rt);
        return rt;
    }

    rx_cfg.stackDepth = 4096;
    rx_cfg.priority = THREAD_PRIO_3;
    rx_cfg.thrdname = "role_uart_rx";
    rt = tal_thread_create_and_start(&s_role_rx_thread, NULL, NULL,
                                     __role_uart_rx_task, NULL, &rx_cfg);
    if (rt != OPRT_OK) {
        PR_ERR("[ROLE_WAKE] RX task create failed: %d", rt);
        return rt;
    }

    s_role_service_started = true;
    PR_NOTICE("[ROLE_WAKE] UART2 ready: RX=P30 TX=P31 9600 8N1");

    return OPRT_OK;
}

OPERATE_RET role_wakeup_uart_init(void)
{
    return tal_event_subscribe(EVENT_MQTT_CONNECTED, "role_wakeup_uart",
                               __role_wakeup_start, SUBSCRIBE_TYPE_NORMAL);
}
