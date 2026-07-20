#include <Arduino.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <esp_arduino_version.h>
#include <esp_system.h>

#include "../include/board_config.h"
#include "../include/smart_home_protocol.h"

#if __has_include("../include/secrets.h")
#include "../include/secrets.h"
#else
#define HOME_WIFI_SSID "YOUR_HOTSPOT_SSID"
#define HOME_WIFI_PASSWORD "YOUR_HOTSPOT_PASSWORD"
#warning "Copy include/secrets.h.example to include/secrets.h and set hotspot credentials"
#endif

#ifndef ENABLE_LEGACY_OPCODE_TEST
#define ENABLE_LEGACY_OPCODE_TEST 1
#endif

struct DeviceState {
    bool living;
    bool bedroom;
    uint8_t red;
    uint8_t green;
    uint8_t blue;
    uint8_t airConditionerSpeed;
};

struct AckCacheEntry {
    bool valid;
    IPAddress peer;
    uint16_t seq;
    HomeFrame response;
};

static WiFiUDP udp;
static DeviceState state = {};
static AckCacheEntry ackCache[8] = {};
static uint8_t ackCacheNext = 0;
static uint32_t bootId = 0;
static uint32_t lastAnnounceMs = 0;
static uint32_t lastWifiAttemptMs = 0;
static bool wifiAttempted = false;
static bool udpStarted = false;

static void attachPwm(uint8_t pin, uint8_t channel, uint32_t frequency, uint8_t resolution)
{
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    (void)channel;
    if (!ledcAttach(pin, frequency, resolution)) {
        Serial.printf("[HOME_RX] failed to attach PWM pin %u\n", pin);
    }
#else
    ledcSetup(channel, frequency, resolution);
    ledcAttachPin(pin, channel);
#endif
}

static void writePwm(uint8_t pin, uint8_t channel, uint32_t duty)
{
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    (void)channel;
    ledcWrite(pin, duty);
#else
    (void)pin;
    ledcWrite(channel, duty);
#endif
}

static void writeRgb(uint8_t r, uint8_t g, uint8_t b)
{
    state.red = r;
    state.green = g;
    state.blue = b;
    writePwm(HOME_PIN_RGB_R, HOME_RGB_CHANNEL_R, r);
    writePwm(HOME_PIN_RGB_G, HOME_RGB_CHANNEL_G, g);
    writePwm(HOME_PIN_RGB_B, HOME_RGB_CHANNEL_B, b);
}

static void writeAirConditioner(uint8_t speedPercent)
{
    if (speedPercent > 100) speedPercent = 100;

    // Same H-bridge pattern as the reference STM32 project: two direction
    // pins select rotation, while the enable pin receives PWM for speed.
    if (speedPercent == 0) {
        writePwm(HOME_PIN_AC_MOTOR_PWM, HOME_AC_MOTOR_CHANNEL, 0);
        digitalWrite(HOME_PIN_AC_MOTOR_IN1, LOW);
        digitalWrite(HOME_PIN_AC_MOTOR_IN2, LOW);
    } else {
        digitalWrite(HOME_PIN_AC_MOTOR_IN1, HIGH);
        digitalWrite(HOME_PIN_AC_MOTOR_IN2, LOW);
        const uint32_t duty = map(speedPercent, 0, 100, 0,
                                  (1UL << HOME_AC_MOTOR_PWM_BITS) - 1UL);
        writePwm(HOME_PIN_AC_MOTOR_PWM, HOME_AC_MOTOR_CHANNEL, duty);
    }
    state.airConditionerSpeed = speedPercent;
}

static void initDevices()
{
    pinMode(HOME_PIN_LIGHT_LIVING, OUTPUT);
    pinMode(HOME_PIN_LIGHT_BEDROOM, OUTPUT);
    digitalWrite(HOME_PIN_LIGHT_LIVING, LOW);
    digitalWrite(HOME_PIN_LIGHT_BEDROOM, LOW);

    attachPwm(HOME_PIN_RGB_R, HOME_RGB_CHANNEL_R, HOME_RGB_PWM_FREQ, HOME_RGB_PWM_BITS);
    attachPwm(HOME_PIN_RGB_G, HOME_RGB_CHANNEL_G, HOME_RGB_PWM_FREQ, HOME_RGB_PWM_BITS);
    attachPwm(HOME_PIN_RGB_B, HOME_RGB_CHANNEL_B, HOME_RGB_PWM_FREQ, HOME_RGB_PWM_BITS);
    writeRgb(0, 0, 0);

    pinMode(HOME_PIN_AC_MOTOR_IN1, OUTPUT);
    pinMode(HOME_PIN_AC_MOTOR_IN2, OUTPUT);
    digitalWrite(HOME_PIN_AC_MOTOR_IN1, LOW);
    digitalWrite(HOME_PIN_AC_MOTOR_IN2, LOW);
    attachPwm(HOME_PIN_AC_MOTOR_PWM, HOME_AC_MOTOR_CHANNEL,
              HOME_AC_MOTOR_PWM_FREQ, HOME_AC_MOTOR_PWM_BITS);
    writeAirConditioner(0);
}

static uint32_t deviceStateValue(uint8_t device)
{
    switch (device) {
    case HOME_DEVICE_LIGHT_LIVING:  return state.living ? 1u : 0u;
    case HOME_DEVICE_LIGHT_BEDROOM: return state.bedroom ? 1u : 0u;
    case HOME_DEVICE_COLOR_BULB:    return homeProtoPackRgb(state.red, state.green, state.blue);
    case HOME_DEVICE_AIR_CONDITIONER:return state.airConditionerSpeed;
    default:                        return 0;
    }
}

static uint8_t executeCommand(const HomeFrame &request)
{
    switch (request.device) {
    case HOME_DEVICE_LIGHT_LIVING:
        if (request.action == HOME_ACTION_ON) state.living = true;
        else if (request.action == HOME_ACTION_OFF) state.living = false;
        else if (request.action == HOME_ACTION_TOGGLE) state.living = !state.living;
        else return HOME_STATUS_UNKNOWN_ACTION;
        digitalWrite(HOME_PIN_LIGHT_LIVING, state.living ? HIGH : LOW);
        return HOME_STATUS_OK;

    case HOME_DEVICE_LIGHT_BEDROOM:
        if (request.action == HOME_ACTION_ON) state.bedroom = true;
        else if (request.action == HOME_ACTION_OFF) state.bedroom = false;
        else if (request.action == HOME_ACTION_TOGGLE) state.bedroom = !state.bedroom;
        else return HOME_STATUS_UNKNOWN_ACTION;
        digitalWrite(HOME_PIN_LIGHT_BEDROOM, state.bedroom ? HIGH : LOW);
        return HOME_STATUS_OK;

    case HOME_DEVICE_COLOR_BULB: {
        uint8_t r = state.red;
        uint8_t g = state.green;
        uint8_t b = state.blue;
        if (request.action == HOME_ACTION_SET_COLOR) {
            homeProtoUnpackRgb(request.param, r, g, b);
        } else if (request.action == HOME_ACTION_OFF) {
            r = g = b = 0;
        } else if (request.action == HOME_ACTION_ON) {
            if (r == 0 && g == 0 && b == 0) r = g = b = 255;
        } else if (request.action == HOME_ACTION_TOGGLE) {
            if (r != 0 || g != 0 || b != 0) r = g = b = 0;
            else r = g = b = 255;
        } else {
            return HOME_STATUS_UNKNOWN_ACTION;
        }
        writeRgb(r, g, b);
        return HOME_STATUS_OK;
    }

    case HOME_DEVICE_AIR_CONDITIONER:
        if (request.action == HOME_ACTION_OFF) {
            writeAirConditioner(0);
        } else if (request.action == HOME_ACTION_ON) {
            const uint8_t speed = state.airConditionerSpeed > 0
                                    ? state.airConditionerSpeed
                                    : HOME_AC_DEFAULT_SPEED;
            writeAirConditioner(speed);
        } else if (request.action == HOME_ACTION_SET_SPEED) {
            if (request.param > 100u) return HOME_STATUS_BAD_PARAM;
            writeAirConditioner(static_cast<uint8_t>(request.param));
        } else {
            return HOME_STATUS_UNKNOWN_ACTION;
        }
        return HOME_STATUS_OK;

    case HOME_DEVICE_DOORBELL:
        return HOME_STATUS_UNKNOWN_DEVICE;
    default:
        return HOME_STATUS_UNKNOWN_DEVICE;
    }
}

static void sendFrame(const HomeFrame &frame, const IPAddress &ip, uint16_t port)
{
    uint8_t data[HOME_PROTO_FRAME_SIZE];
    homeProtoEncode(frame, data);
    udp.beginPacket(ip, port);
    udp.write(data, sizeof(data));
    udp.endPacket();
}

static AckCacheEntry *findCachedAck(const IPAddress &peer, uint16_t seq)
{
    for (auto &entry : ackCache) {
        if (entry.valid && entry.peer == peer && entry.seq == seq) return &entry;
    }
    return nullptr;
}

static void cacheAck(const IPAddress &peer, const HomeFrame &response)
{
    AckCacheEntry &entry = ackCache[ackCacheNext++ % 8];
    entry.valid = true;
    entry.peer = peer;
    entry.seq = response.seq;
    entry.response = response;
}

static void handleFrame(const HomeFrame &request, const IPAddress &peer, uint16_t port)
{
    if (request.type == HOME_MSG_COMMAND) {
        if (AckCacheEntry *cached = findCachedAck(peer, request.seq)) {
            Serial.printf("[HOME_RX] duplicate seq=%u, resend cached ACK\n", request.seq);
            sendFrame(cached->response, peer, port);
            return;
        }

        HomeFrame response = {};
        response.type = HOME_MSG_ACK;
        response.seq = request.seq;
        response.device = request.device;
        response.action = executeCommand(request);
        response.param = deviceStateValue(request.device);
        cacheAck(peer, response);
        sendFrame(response, peer, port);
        Serial.printf("[HOME_RX] command seq=%u dev=0x%02X action=0x%02X status=%u\n",
                      request.seq, request.device, request.action, response.action);
        return;
    }

    if (request.type == HOME_MSG_STATE_QUERY) {
        HomeFrame response = {};
        response.type = HOME_MSG_STATE_REPORT;
        response.seq = request.seq;
        response.device = request.device;
        response.action = (request.device >= HOME_DEVICE_LIGHT_LIVING &&
                           request.device <= HOME_DEVICE_AIR_CONDITIONER)
                              ? HOME_STATUS_OK
                              : HOME_STATUS_UNKNOWN_DEVICE;
        response.param = deviceStateValue(request.device);
        sendFrame(response, peer, port);
    }
}

#if ENABLE_LEGACY_OPCODE_TEST
static void handleLegacyOpcode(uint8_t opcode)
{
    switch (opcode) {
    case 0x00: state.living = true;  digitalWrite(HOME_PIN_LIGHT_LIVING, HIGH); break;
    case 0x01: state.living = false; digitalWrite(HOME_PIN_LIGHT_LIVING, LOW); break;
    case 0x02: state.bedroom = true; digitalWrite(HOME_PIN_LIGHT_BEDROOM, HIGH); break;
    case 0x03: state.bedroom = false;digitalWrite(HOME_PIN_LIGHT_BEDROOM, LOW); break;
    case 0x04: writeAirConditioner(HOME_AC_DEFAULT_SPEED); break;
    case 0x05: writeAirConditioner(0); break;
    case 0x06: writeAirConditioner(30); break;
    case 0x07: writeAirConditioner(60); break;
    case 0x08: writeAirConditioner(100); break;
    default: Serial.printf("[HOME_RX] unknown legacy opcode 0x%02X\n", opcode); return;
    }
    Serial.printf("[HOME_RX] legacy opcode 0x%02X executed\n", opcode);
}
#endif

static void logUdpPacket(const IPAddress &peer, uint16_t port,
                         const uint8_t *data, size_t captured, size_t packetSize)
{
    Serial.printf("[HOME_RX] UDP from %s:%u len=%u hex=",
                  peer.toString().c_str(), port, static_cast<unsigned>(packetSize));
    for (size_t i = 0; i < captured; ++i) {
        Serial.printf("%02X%s", data[i], (i + 1 < captured) ? " " : "");
    }
    if (captured < packetSize) Serial.print(" ...");

    Serial.print(" ascii=\"");
    for (size_t i = 0; i < captured; ++i) {
        const uint8_t ch = data[i];
        Serial.write((ch >= 32 && ch <= 126) ? ch : '.');
    }
    if (captured < packetSize) Serial.print("...");
    Serial.println("\"");
}

static void serviceUdp()
{
    const int packetSize = udp.parsePacket();
    if (packetSize <= 0) return;

    static constexpr size_t RX_CAPTURE_MAX = 64;
    uint8_t data[RX_CAPTURE_MAX];
    const IPAddress peer = udp.remoteIP();
    const uint16_t port = udp.remotePort();
    const size_t toRead = static_cast<size_t>(packetSize) < sizeof(data)
                            ? static_cast<size_t>(packetSize)
                            : sizeof(data);
    const int received = udp.read(data, toRead);
    while (udp.available()) udp.read();
    const size_t captured = received > 0 ? static_cast<size_t>(received) : 0;

    logUdpPacket(peer, port, data, captured, static_cast<size_t>(packetSize));

#if ENABLE_LEGACY_OPCODE_TEST
    if (packetSize == 1 && captured == 1) {
        handleLegacyOpcode(data[0]);
        return;
    }
#endif

    if (packetSize != HOME_PROTO_FRAME_SIZE) {
        Serial.printf("[HOME_RX] ignored packet: expected %u-byte protocol frame\n",
                      HOME_PROTO_FRAME_SIZE);
        return;
    }

    HomeFrame request = {};
    if (!homeProtoDecode(data, captured, request)) {
        Serial.println("[HOME_RX] rejected invalid frame");
        return;
    }
    handleFrame(request, peer, port);
}

static void sendAnnounce()
{
    HomeFrame frame = {};
    frame.type = HOME_MSG_ANNOUNCE;
    frame.seq = 0;
    frame.device = HOME_DEVICE_ALL;
    frame.action = HOME_STATUS_OK;
    frame.param = bootId;
    sendFrame(frame, IPAddress(255, 255, 255, 255), HOME_T5AI_PORT);
}

static void connectWifi()
{
    if (WiFi.status() == WL_CONNECTED) return;
    if (wifiAttempted && millis() - lastWifiAttemptMs < 5000) return;
    wifiAttempted = true;
    lastWifiAttemptMs = millis();
    Serial.printf("[HOME_RX] connecting to hotspot %s\n", HOME_WIFI_SSID);
    WiFi.disconnect();
    WiFi.begin(HOME_WIFI_SSID, HOME_WIFI_PASSWORD);
}

void setup()
{
    Serial.begin(115200);
    delay(200);
    bootId = esp_random();
    initDevices();
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    connectWifi();
    Serial.printf("[HOME_RX] boot id=%lu\n", static_cast<unsigned long>(bootId));
}

void loop()
{
    connectWifi();

    if (WiFi.status() == WL_CONNECTED) {
        if (!udpStarted) {
            udpStarted = udp.begin(HOME_COMMAND_PORT) == 1;
            Serial.printf("[HOME_RX] Wi-Fi IP=%s UDP=%s\n", WiFi.localIP().toString().c_str(),
                          udpStarted ? "ready" : "failed");
        }
        if (udpStarted) {
            serviceUdp();
            if (millis() - lastAnnounceMs >= HOME_ANNOUNCE_MS) {
                lastAnnounceMs = millis();
                sendAnnounce();
            }
        }
    } else if (udpStarted) {
        udp.stop();
        udpStarted = false;
    }

    delay(2);
}
