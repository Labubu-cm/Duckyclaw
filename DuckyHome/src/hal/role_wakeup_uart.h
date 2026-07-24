/**
 * @file role_wakeup_uart.h
 * @brief UART2 multi-wake role selector for the chat bot.
 */

#ifndef __ROLE_WAKEUP_UART_H__
#define __ROLE_WAKEUP_UART_H__

#include "tuya_cloud_types.h"

#ifdef __cplusplus
extern "C" {
#endif

OPERATE_RET role_wakeup_uart_init(void);

#ifdef __cplusplus
}
#endif

#endif /* __ROLE_WAKEUP_UART_H__ */
