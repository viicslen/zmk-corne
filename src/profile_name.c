#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zmk/event_manager.h>

#include "profile_name.h"

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

ZMK_EVENT_IMPL(zmk_profile_name_changed);

#if IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL)

#include <zephyr/bluetooth/conn.h>
#include <zephyr/settings/settings.h>
#include <zmk/ble.h>
#include <zmk/endpoints.h>
#include <zmk/events/ble_active_profile_changed.h>
#include <zmk/events/endpoint_changed.h>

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

// Relay writes are dropped until the peripheral link is encrypted and its GATT handles are
// discovered, so resend once that has had time to finish.
// shortcut: fixed delay, not a discovery-complete hook; if it's missed, the name appears on the
// next profile switch.
static void security_changed(struct bt_conn *conn, bt_security_t level,
                             enum bt_security_err err) {
    struct bt_conn_info info;
    if (err == BT_SECURITY_ERR_SUCCESS && bt_conn_get_info(conn, &info) == 0 &&
        info.role == BT_CONN_ROLE_CENTRAL) {
        k_work_reschedule(&send_work, K_SECONDS(5));
    }
}

BT_CONN_CB_DEFINE(profile_name_conn_cb) = {.security_changed = security_changed};

ZMK_RELAY_EVENT_CENTRAL_TO_PERIPHERAL(zmk_profile_name_changed, pn, );

#else

ZMK_RELAY_EVENT_HANDLE(zmk_profile_name_changed, pn, );

#endif
