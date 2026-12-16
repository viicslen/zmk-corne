#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zmk/event_manager.h>

#include "relay.h"

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

ZMK_EVENT_IMPL(zmk_profile_name_changed);
ZMK_EVENT_IMPL(zmk_encoder_turned);
ZMK_EVENT_IMPL(zmk_layer_name_changed);

#if IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL)

#include <zephyr/bluetooth/conn.h>
#include <zephyr/settings/settings.h>
#include <zmk/ble.h>
#include <zmk/endpoints.h>
#include <zmk/events/ble_active_profile_changed.h>
#include <zmk/events/endpoint_changed.h>
#include <zmk/events/sensor_event.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/keymap.h>
#include <zmk/split/central.h>

struct name_lookup {
    const char *addr;
    char *out;
};

static int name_lookup_cb(const char *key, size_t len, settings_read_cb read_cb, void *cb_arg,
                          void *param) {
    struct name_lookup *lookup = param;
    if (key != NULL && strcmp(key, lookup->addr) == 0) {
        ssize_t rc = read_cb(cb_arg, lookup->out, PROFILE_NAME_LEN - 1);
        lookup->out[rc > 0 ? rc : 0] = '\0';
    }
    return 0;
}

static void send_profile_name(struct k_work *work) {
    char name[PROFILE_NAME_LEN] = {0};

    if (zmk_endpoints_selected().transport == ZMK_TRANSPORT_BLE) {
        char addr[BT_ADDR_STR_LEN];
        bt_addr_to_str(&zmk_ble_active_profile_addr()->a, addr, sizeof(addr));

        // zmk-module-ble-management stores names under "ble_mgmt/name/<host address>"
        // but doesn't expose them to other code.
        struct name_lookup lookup = {.addr = addr, .out = name};
        settings_load_subtree_direct("ble_mgmt/name", name_lookup_cb, &lookup);
    }

    size_t len = strlen(name);
    for (size_t offset = 0; offset <= len; offset += PROFILE_NAME_CHUNK_LEN) {
        struct zmk_profile_name_changed ev = {.offset = offset};
        memcpy(ev.text, name + offset, MIN(PROFILE_NAME_CHUNK_LEN, PROFILE_NAME_LEN - offset));
        raise_zmk_profile_name_changed(ev);
    }
}

static K_WORK_DELAYABLE_DEFINE(send_work, send_profile_name);

static int profile_name_listener(const zmk_event_t *eh) {
    k_work_reschedule(&send_work, K_NO_WAIT);
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(profile_name_sender, profile_name_listener);
ZMK_SUBSCRIPTION(profile_name_sender, zmk_ble_active_profile_changed);
ZMK_SUBSCRIPTION(profile_name_sender, zmk_endpoint_changed);

static void send_layer_name(struct k_work *work) {
    zmk_keymap_layer_index_t index = zmk_keymap_highest_layer_active();
    const char *name = zmk_keymap_layer_name(zmk_keymap_layer_index_to_id(index));
    struct zmk_layer_name_changed ev = {0};

    if (name != NULL && name[0] != '\0') {
        strncpy(ev.name, name, LAYER_NAME_LEN - 1);
    } else {
        snprintf(ev.name, LAYER_NAME_LEN, "Layer %d", index);
    }
    raise_zmk_layer_name_changed(ev);
}

static K_WORK_DELAYABLE_DEFINE(layer_work, send_layer_name);

// Momentary layers flip twice per keypress; coalesce so bursts can't overflow the relay queue
// and leave a stale layer on screen.
static int layer_listener(const zmk_event_t *eh) {
    k_work_reschedule(&layer_work, K_MSEC(30));
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(layer_name_sender, layer_listener);
ZMK_SUBSCRIPTION(layer_name_sender, zmk_layer_state_changed);

// Relay writes are dropped until the peripheral link is encrypted and its GATT handles are
// discovered, so resend once that has had time to finish.
// shortcut: fixed delay, not a discovery-complete hook; if it's missed, the name and layer appear
// on the next profile switch and layer change.
static void security_changed(struct bt_conn *conn, bt_security_t level,
                             enum bt_security_err err) {
    struct bt_conn_info info;
    if (err == BT_SECURITY_ERR_SUCCESS && bt_conn_get_info(conn, &info) == 0 &&
        info.role == BT_CONN_ROLE_CENTRAL) {
        k_work_reschedule(&send_work, K_SECONDS(5));
        k_work_reschedule(&layer_work, K_SECONDS(5));
    }
}

BT_CONN_CB_DEFINE(profile_name_conn_cb) = {.security_changed = security_changed};

ZMK_RELAY_EVENT_CENTRAL_TO_PERIPHERAL(zmk_profile_name_changed, pn, );

// Each detent would otherwise be a relay write, and the relay queue only holds 5.
#define ENCODER_RELAY_MIN_INTERVAL_MS 300

static int encoder_listener(const zmk_event_t *eh) {
    static int64_t last_sent = -ENCODER_RELAY_MIN_INTERVAL_MS;
    const struct zmk_sensor_event *ev = as_zmk_sensor_event(eh);
    int64_t now = k_uptime_get();

    if (ev != NULL && now - last_sent >= ENCODER_RELAY_MIN_INTERVAL_MS) {
        last_sent = now;
        raise_zmk_encoder_turned((struct zmk_encoder_turned){.sensor_index = ev->sensor_index});
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(encoder_turned_sender, encoder_listener);
ZMK_SUBSCRIPTION(encoder_turned_sender, zmk_sensor_event);

ZMK_RELAY_EVENT_CENTRAL_TO_PERIPHERAL(zmk_encoder_turned, et, );
ZMK_RELAY_EVENT_CENTRAL_TO_PERIPHERAL(zmk_layer_name_changed, ln, );

#else

ZMK_RELAY_EVENT_HANDLE(zmk_profile_name_changed, pn, );
ZMK_RELAY_EVENT_HANDLE(zmk_encoder_turned, et, );
ZMK_RELAY_EVENT_HANDLE(zmk_layer_name_changed, ln, );

#endif
