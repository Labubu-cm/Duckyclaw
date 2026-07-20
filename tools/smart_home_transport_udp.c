#include "smart_home_transport_udp.h"

#include "tal_api.h"
#include "tal_mutex.h"
#include "tal_network.h"

#ifndef SMART_HOME_UDP_LOCAL_PORT
#define SMART_HOME_UDP_LOCAL_PORT 4211
#endif
#ifndef SMART_HOME_UDP_REMOTE_PORT
#define SMART_HOME_UDP_REMOTE_PORT 4210
#endif
#ifndef SMART_HOME_UDP_ACK_TIMEOUT_MS
#define SMART_HOME_UDP_ACK_TIMEOUT_MS 300
#endif
#ifndef SMART_HOME_UDP_RETRY_COUNT
#define SMART_HOME_UDP_RETRY_COUNT 3
#endif
#ifndef SMART_HOME_UDP_OFFLINE_TIMEOUT_MS
#define SMART_HOME_UDP_OFFLINE_TIMEOUT_MS 3000
#endif

#define HOME_BROADCAST_ADDR ((TUYA_IP_ADDR_T)0xFFFFFFFFu)

static MUTEX_HANDLE   s_udp_mutex = NULL;
static int            s_udp_fd = -1;
static uint16_t       s_next_seq = 1;
static TUYA_IP_ADDR_T s_receiver_ip = 0;
static SYS_TIME_T     s_last_seen_ms = 0;

static OPERATE_RET __ensure_socket(void)
{
    OPERATE_RET rt;

    if (s_udp_fd >= 0) return OPRT_OK;

    s_udp_fd = tal_net_socket_create(PROTOCOL_UDP);
    if (s_udp_fd < 0) {
        PR_ERR("[HOME_UDP] create socket failed");
        return OPRT_NETWORK_ERROR;
    }

    tal_net_set_reuse(s_udp_fd);
    tal_net_set_broadcast(s_udp_fd);
    rt = tal_net_set_timeout(s_udp_fd, SMART_HOME_UDP_ACK_TIMEOUT_MS, TRANS_RECV);
    if (rt != OPRT_OK) {
        PR_WARN("[HOME_UDP] set recv timeout failed: %d", rt);
    }

    if (tal_net_bind(s_udp_fd, (TUYA_IP_ADDR_T)0, (uint16_t)SMART_HOME_UDP_LOCAL_PORT) < 0) {
        PR_ERR("[HOME_UDP] bind port %d failed: %d", SMART_HOME_UDP_LOCAL_PORT,
               tal_net_get_errno());
        tal_net_close(s_udp_fd);
        s_udp_fd = -1;
        return OPRT_NETWORK_ERROR;
    }

    PR_NOTICE("[HOME_UDP] ready local=%d remote=%d", SMART_HOME_UDP_LOCAL_PORT,
              SMART_HOME_UDP_REMOTE_PORT);
    return OPRT_OK;
}

static OPERATE_RET __map_remote_status(uint8_t status)
{
    switch (status) {
    case HOME_STATUS_OK:             return OPRT_OK;
    case HOME_STATUS_UNKNOWN_DEVICE:
    case HOME_STATUS_UNKNOWN_ACTION: return OPRT_NOT_SUPPORTED;
    case HOME_STATUS_BAD_PARAM:      return OPRT_INVALID_PARM;
    case HOME_STATUS_BUSY:           return OPRT_RESOURCE_NOT_READY;
    default:                         return OPRT_COM_ERROR;
    }
}

static OPERATE_RET __exchange(uint8_t request_type, uint8_t expected_type,
                              uint8_t device, uint8_t action, uint32_t param,
                              uint8_t *response_status, uint32_t *response_param)
{
    uint8_t tx_buf[HOME_PROTO_FRAME_SIZE];
    uint8_t rx_buf[HOME_PROTO_FRAME_SIZE];
    HOME_FRAME_T tx;
    HOME_FRAME_T rx;
    TUYA_IP_ADDR_T src_ip;
    uint16_t src_port;
    TUYA_IP_ADDR_T target_ip;
    OPERATE_RET rt;
    int retry;

    if (!s_udp_mutex) {
        rt = smart_home_udp_init();
        if (rt != OPRT_OK) return rt;
    }

    tal_mutex_lock(s_udp_mutex);
    rt = __ensure_socket();
    if (rt != OPRT_OK) goto out;

    tx.type = request_type;
    tx.seq = s_next_seq++;
    if (s_next_seq == 0) s_next_seq = 1;
    tx.device = device;
    tx.action = action;
    tx.param = param;
    home_proto_encode(&tx, tx_buf);

    target_ip = s_receiver_ip ? s_receiver_ip : HOME_BROADCAST_ADDR;
    rt = OPRT_TIMEOUT;

    for (retry = 0; retry < SMART_HOME_UDP_RETRY_COUNT; ++retry) {
        int receive_budget = 4;
        TUYA_ERRNO sent = tal_net_send_to(s_udp_fd, tx_buf, sizeof(tx_buf), target_ip,
                                          (uint16_t)SMART_HOME_UDP_REMOTE_PORT);
        if (sent != (TUYA_ERRNO)sizeof(tx_buf)) {
            PR_WARN("[HOME_UDP] send failed seq=%u retry=%d err=%d", tx.seq, retry,
                    tal_net_get_errno());
            rt = OPRT_NETWORK_ERROR;
            continue;
        }

        PR_DEBUG("[HOME_UDP] tx seq=%u dev=%u action=%u retry=%d", tx.seq, device,
                 action, retry);

        while (receive_budget-- > 0) {
            TUYA_ERRNO received;
            src_ip = 0;
            src_port = 0;
            received = tal_net_recvfrom(s_udp_fd, rx_buf, sizeof(rx_buf), &src_ip, &src_port);
            if (received <= 0) break;
            if (!home_proto_decode(rx_buf, (size_t)received, &rx)) continue;

            if (rx.type == HOME_MSG_ANNOUNCE) {
                s_receiver_ip = src_ip;
                s_last_seen_ms = tal_system_get_millisecond();
                target_ip = src_ip;
                PR_NOTICE("[HOME_UDP] receiver discovered boot_id=%lu",
                          (unsigned long)rx.param);
                continue;
            }

            if (rx.type != expected_type || rx.seq != tx.seq || rx.device != device) {
                continue;
            }

            s_receiver_ip = src_ip;
            s_last_seen_ms = tal_system_get_millisecond();
            if (response_status) *response_status = rx.action;
            if (response_param) *response_param = rx.param;
            rt = __map_remote_status(rx.action);
            PR_NOTICE("[HOME_UDP] rx seq=%u type=%u status=%u rtt_ok", rx.seq,
                      rx.type, rx.action);
            goto out;
        }

        /* If the cached unicast address stopped responding, retry discovery by broadcast. */
        target_ip = HOME_BROADCAST_ADDR;
    }

    PR_ERR("[HOME_UDP] timeout seq=%u dev=%u action=%u", tx.seq, device, action);
    s_receiver_ip = 0;
    s_last_seen_ms = 0;

out:
    tal_mutex_unlock(s_udp_mutex);
    return rt;
}

OPERATE_RET smart_home_udp_init(void)
{
    OPERATE_RET rt = OPRT_OK;

    if (!s_udp_mutex) {
        rt = tal_mutex_create_init(&s_udp_mutex);
        if (rt != OPRT_OK) return rt;
    }
    return __ensure_socket();
}

OPERATE_RET smart_home_udp_command(uint8_t device, uint8_t action, uint32_t param,
                                   uint8_t *remote_status, uint32_t *remote_state)
{
    OPERATE_RET rt;
    uint32_t confirmed_state = 0;
    bool state_matches = false;

    rt = __exchange(HOME_MSG_COMMAND, HOME_MSG_ACK, device, action, param,
                    remote_status, remote_state);
    if (rt == OPRT_OK) {
        return OPRT_OK;
    }

    /* UDP ACK may be lost even though the receiver already applied the command.
     * For commands with a deterministic end state, query the physical state
     * before reporting failure to the Agent. */
    if (rt != OPRT_TIMEOUT && rt != OPRT_NETWORK_ERROR) {
        return rt;
    }

    if (smart_home_udp_query(device, &confirmed_state) != OPRT_OK) {
        return rt;
    }

    switch (action) {
    case HOME_ACTION_OFF:
        state_matches = (confirmed_state == 0u);
        break;
    case HOME_ACTION_ON:
        state_matches = (confirmed_state != 0u);
        break;
    case HOME_ACTION_SET_COLOR:
        state_matches = ((confirmed_state & 0x00FFFFFFu) == (param & 0x00FFFFFFu));
        break;
    case HOME_ACTION_SET_SPEED:
        state_matches = (confirmed_state == param);
        break;
    default:
        break;
    }

    if (!state_matches) {
        return rt;
    }

    if (remote_status) {
        *remote_status = HOME_STATUS_OK;
    }
    if (remote_state) {
        *remote_state = confirmed_state;
    }
    PR_NOTICE("[HOME_UDP] command confirmed by state query dev=%u action=%u state=%lu",
              device, action, (unsigned long)confirmed_state);
    return OPRT_OK;
}

OPERATE_RET smart_home_udp_query(uint8_t device, uint32_t *remote_state)
{
    return __exchange(HOME_MSG_STATE_QUERY, HOME_MSG_STATE_REPORT, device, 0, 0,
                      NULL, remote_state);
}

bool smart_home_udp_is_online(void)
{
    SYS_TIME_T now;
    if (!s_receiver_ip || !s_last_seen_ms) return false;
    now = tal_system_get_millisecond();
    return (SYS_TIME_T)(now - s_last_seen_ms) <= (SYS_TIME_T)SMART_HOME_UDP_OFFLINE_TIMEOUT_MS;
}
