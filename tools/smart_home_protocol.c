#include "smart_home_protocol.h"

uint16_t home_proto_crc16(const uint8_t *data, size_t len)
{
    uint16_t crc = 0xFFFFu;
    size_t i;
    uint8_t bit;

    if (!data) return crc;

    for (i = 0; i < len; ++i) {
        crc ^= (uint16_t)data[i] << 8;
        for (bit = 0; bit < 8; ++bit) {
            crc = (crc & 0x8000u) ? (uint16_t)((crc << 1) ^ 0x1021u)
                                  : (uint16_t)(crc << 1);
        }
    }
    return crc;
}

void home_proto_encode(const HOME_FRAME_T *frame, uint8_t out[HOME_PROTO_FRAME_SIZE])
{
    uint16_t crc;

    if (!frame || !out) return;

    out[0]  = HOME_PROTO_MAGIC_0;
    out[1]  = HOME_PROTO_MAGIC_1;
    out[2]  = HOME_PROTO_VERSION;
    out[3]  = frame->type;
    out[4]  = (uint8_t)(frame->seq & 0xFFu);
    out[5]  = (uint8_t)((frame->seq >> 8) & 0xFFu);
    out[6]  = frame->device;
    out[7]  = frame->action;
    out[8]  = (uint8_t)(frame->param & 0xFFu);
    out[9]  = (uint8_t)((frame->param >> 8) & 0xFFu);
    out[10] = (uint8_t)((frame->param >> 16) & 0xFFu);
    out[11] = (uint8_t)((frame->param >> 24) & 0xFFu);
    crc = home_proto_crc16(out, 12);
    out[12] = (uint8_t)(crc & 0xFFu);
    out[13] = (uint8_t)((crc >> 8) & 0xFFu);
}

bool home_proto_decode(const uint8_t *data, size_t len, HOME_FRAME_T *frame)
{
    uint16_t received_crc;

    if (!data || !frame || len != HOME_PROTO_FRAME_SIZE) return false;
    if (data[0] != HOME_PROTO_MAGIC_0 || data[1] != HOME_PROTO_MAGIC_1 ||
        data[2] != HOME_PROTO_VERSION) {
        return false;
    }

    received_crc = (uint16_t)data[12] | ((uint16_t)data[13] << 8);
    if (received_crc != home_proto_crc16(data, 12)) return false;

    frame->type   = data[3];
    frame->seq    = (uint16_t)data[4] | ((uint16_t)data[5] << 8);
    frame->device = data[6];
    frame->action = data[7];
    frame->param  = (uint32_t)data[8] |
                    ((uint32_t)data[9] << 8) |
                    ((uint32_t)data[10] << 16) |
                    ((uint32_t)data[11] << 24);
    return true;
}
