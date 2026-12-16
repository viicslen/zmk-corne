#pragma once

#include <zmk/event_manager.h>

// zmk-module-ble-management caps names at 31 chars
#define PROFILE_NAME_LEN 32

// Relay events are limited to 14 data bytes (20-byte GATT writes), so the name is sent in
// chunks. The chunk holding the terminating NUL is the last one. Empty name when not on BLE.
#define PROFILE_NAME_CHUNK_LEN 13

struct zmk_profile_name_changed {
    uint8_t offset;
    char text[PROFILE_NAME_CHUNK_LEN];
};

ZMK_EVENT_DECLARE(zmk_profile_name_changed);

// Same relay size limit; layer names longer than 13 chars are cut short.
#define LAYER_NAME_LEN 14

struct zmk_layer_name_changed {
    char name[LAYER_NAME_LEN];
};

ZMK_EVENT_DECLARE(zmk_layer_name_changed);

// Raised on the right half when the left half's encoder turns; throttled at the sender.
struct zmk_encoder_turned {
    uint8_t sensor_index;
};

ZMK_EVENT_DECLARE(zmk_encoder_turned);
