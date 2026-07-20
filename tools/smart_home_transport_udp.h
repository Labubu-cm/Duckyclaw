#ifndef __SMART_HOME_TRANSPORT_UDP_H__
#define __SMART_HOME_TRANSPORT_UDP_H__

#include "smart_home_protocol.h"
#include "tuya_cloud_types.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

OPERATE_RET smart_home_udp_init(void);
OPERATE_RET smart_home_udp_command(uint8_t device, uint8_t action, uint32_t param,
                                   uint8_t *remote_status, uint32_t *remote_state);
OPERATE_RET smart_home_udp_query(uint8_t device, uint32_t *remote_state);
bool smart_home_udp_is_online(void);

#ifdef __cplusplus
}
#endif

#endif /* __SMART_HOME_TRANSPORT_UDP_H__ */
