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
