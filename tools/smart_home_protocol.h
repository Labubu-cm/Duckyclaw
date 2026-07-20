#ifndef __SMART_HOME_PROTOCOL_H__
#define __SMART_HOME_PROTOCOL_H__

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HOME_PROTO_MAGIC_0       0xDCu
#define HOME_PROTO_MAGIC_1       0x4Cu
#define HOME_PROTO_VERSION       0x01u
#define HOME_PROTO_FRAME_SIZE    14u

typedef enum {
    HOME_MSG_ANNOUNCE     = 0x01,
    HOME_MSG_COMMAND      = 0x10,
    HOME_MSG_ACK          = 0x11,
    HOME_MSG_STATE_QUERY  = 0x20,
    HOME_MSG_STATE_REPORT = 0x21,
} HOME_MSG_TYPE_E;

typedef enum {
    HOME_DEVICE_LIGHT_LIVING  = 0x01,
    HOME_DEVICE_LIGHT_BEDROOM = 0x02,
    HOME_DEVICE_COLOR_BULB    = 0x03,
    /* Keep 0x04 for wire compatibility with the former curtain demo. */
    HOME_DEVICE_AIR_CONDITIONER = 0x04,
    HOME_DEVICE_DOORBELL      = 0x05,
    HOME_DEVICE_ALL           = 0xFF,
} HOME_DEVICE_E;

/* Source compatibility only; new code should use AIR_CONDITIONER. */
#define HOME_DEVICE_CURTAIN HOME_DEVICE_AIR_CONDITIONER

typedef enum {
    HOME_ACTION_OFF       = 0x00,
    HOME_ACTION_ON        = 0x01,
    HOME_ACTION_TOGGLE    = 0x02,
    HOME_ACTION_SET_COLOR = 0x03,
    /* 0x04 now carries an air-conditioner fan speed percentage (0-100). */
    HOME_ACTION_SET_SPEED = 0x04,
    HOME_ACTION_RING      = 0x05,
    HOME_ACTION_STOP      = 0x06,
} HOME_ACTION_E;

/* Source compatibility only; opcode 0x04 now means fan speed. */
#define HOME_ACTION_SET_ANGLE HOME_ACTION_SET_SPEED

typedef enum {
    HOME_STATUS_OK            = 0x00,
    HOME_STATUS_BAD_FRAME     = 0x01,
    HOME_STATUS_UNKNOWN_DEVICE = 0x02,
    HOME_STATUS_UNKNOWN_ACTION = 0x03,
    HOME_STATUS_BAD_PARAM      = 0x04,
    HOME_STATUS_HW_FAILED      = 0x05,
    HOME_STATUS_BUSY           = 0x06,
} HOME_STATUS_E;

typedef struct {
    uint8_t  type;
    uint16_t seq;
    uint8_t  device;
    uint8_t  action;
    uint32_t param;
} HOME_FRAME_T;

uint16_t home_proto_crc16(const uint8_t *data, size_t len);
void home_proto_encode(const HOME_FRAME_T *frame, uint8_t out[HOME_PROTO_FRAME_SIZE]);
bool home_proto_decode(const uint8_t *data, size_t len, HOME_FRAME_T *frame);

static inline uint32_t home_proto_pack_rgb(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16);
}

static inline void home_proto_unpack_rgb(uint32_t value, uint8_t *r, uint8_t *g, uint8_t *b)
{
    if (r) *r = (uint8_t)(value & 0xFFu);
    if (g) *g = (uint8_t)((value >> 8) & 0xFFu);
    if (b) *b = (uint8_t)((value >> 16) & 0xFFu);
}

#ifdef __cplusplus
}
#endif

#endif /* __SMART_HOME_PROTOCOL_H__ */
