#include "../include/smart_home_protocol.h"

uint16_t homeProtoCrc16(const uint8_t *data, size_t len)
{
    uint16_t crc = 0xFFFFu;
    for (size_t i = 0; data && i < len; ++i) {
        crc ^= static_cast<uint16_t>(data[i]) << 8;
        for (uint8_t bit = 0; bit < 8; ++bit) {
            crc = (crc & 0x8000u) ? static_cast<uint16_t>((crc << 1) ^ 0x1021u)
                                  : static_cast<uint16_t>(crc << 1);
        }
    }
    return crc;
}

void homeProtoEncode(const HomeFrame &frame, uint8_t out[HOME_PROTO_FRAME_SIZE])
{
    out[0] = HOME_PROTO_MAGIC_0;
    out[1] = HOME_PROTO_MAGIC_1;
    out[2] = HOME_PROTO_VERSION;
    out[3] = frame.type;
    out[4] = static_cast<uint8_t>(frame.seq & 0xFFu);
    out[5] = static_cast<uint8_t>((frame.seq >> 8) & 0xFFu);
    out[6] = frame.device;
    out[7] = frame.action;
    out[8] = static_cast<uint8_t>(frame.param & 0xFFu);
    out[9] = static_cast<uint8_t>((frame.param >> 8) & 0xFFu);
    out[10] = static_cast<uint8_t>((frame.param >> 16) & 0xFFu);
    out[11] = static_cast<uint8_t>((frame.param >> 24) & 0xFFu);
    const uint16_t crc = homeProtoCrc16(out, 12);
    out[12] = static_cast<uint8_t>(crc & 0xFFu);
    out[13] = static_cast<uint8_t>((crc >> 8) & 0xFFu);
}

bool homeProtoDecode(const uint8_t *data, size_t len, HomeFrame &frame)
{
    if (!data || len != HOME_PROTO_FRAME_SIZE) return false;
    if (data[0] != HOME_PROTO_MAGIC_0 || data[1] != HOME_PROTO_MAGIC_1 ||
        data[2] != HOME_PROTO_VERSION) return false;

    const uint16_t received = static_cast<uint16_t>(data[12]) |
                              (static_cast<uint16_t>(data[13]) << 8);
    if (received != homeProtoCrc16(data, 12)) return false;

    frame.type = data[3];
    frame.seq = static_cast<uint16_t>(data[4]) |
                (static_cast<uint16_t>(data[5]) << 8);
    frame.device = data[6];
    frame.action = data[7];
    frame.param = static_cast<uint32_t>(data[8]) |
                  (static_cast<uint32_t>(data[9]) << 8) |
                  (static_cast<uint32_t>(data[10]) << 16) |
                  (static_cast<uint32_t>(data[11]) << 24);
    return true;
}
