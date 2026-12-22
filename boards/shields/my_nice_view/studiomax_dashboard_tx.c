/*
 * SPDX-License-Identifier: MIT
 * Dedicated StudioMax -> XIAO dashboard link.
 * The existing split and CYD advertiser are not used to send dashboard data.
 */
#include <stdbool.h>
#include <stdint.h>

#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/util.h>

#include <zmk/event_manager.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/keymap.h>

#include "studiomax_dashboard_peer.h"

LOG_MODULE_REGISTER(studiomax_dashboard, LOG_LEVEL_INF);

/* Nordic UART Service RX, on the XIAO. */
static const struct bt_uuid_128 rx_uuid = BT_UUID_INIT_128(
    BT_UUID_128_ENCODE(0x6e400002, 0xb5a3, 0xf393, 0xe0a9, 0xe50e24dcca9e));

/* One short targeted initiation at a time, without owning an explicit scan.
 * Try no more than once per five seconds when the receiver is absent. */
static const struct bt_conn_le_create_param create_params = {
    .options = 0,
    .interval = 96,
    .window = 24,
    .timeout = 100,
};

/* Request 30–45 ms connection interval and no skipped events on this link.
 * Leave the keyboard's existing split and host connection parameters alone. */
static const struct bt_le_conn_param link_params = {
    .interval_min = 24,
    .interval_max = 36,
    .latency = 0,
    .timeout = 300,
};

K_SEM_DEFINE(dashboard_wake, 0, 1);
static struct bt_gatt_discover_params discover_params;
static atomic_t discovery_pending;
static atomic_t rx_handle;

static int dashboard_on_layer_event(const zmk_event_t *event) {
    ARG_UNUSED(event);
    k_sem_give(&dashboard_wake);
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(studiomax_dashboard_layer, dashboard_on_layer_event);
ZMK_SUBSCRIPTION(studiomax_dashboard_layer, zmk_layer_state_changed);

static void find_right_half(struct bt_conn *conn, void *context) {
    bool *ready = context;
    struct bt_conn_info info;

    if (!*ready && !studiomax_is_dashboard_peer(conn) &&
        bt_conn_get_info(conn, &info) == 0 &&
        info.role == BT_CONN_ROLE_CENTRAL &&
        info.state == BT_CONN_STATE_CONNECTED &&
        bt_conn_get_security(conn) >= BT_SECURITY_L2) {
        *ready = true;
    }
}

static bool right_half_ready(void) {
    bool ready = false;
    bt_conn_foreach(BT_CONN_TYPE_LE, find_right_half, &ready);
    return ready;
}

static uint8_t rx_discovered(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                             struct bt_gatt_discover_params *params) {
    ARG_UNUSED(conn);
    ARG_UNUSED(params);
    if (attr != NULL) {
        const struct bt_gatt_chrc *chrc = attr->user_data;
        if ((chrc->properties & BT_GATT_CHRC_WRITE_WITHOUT_RESP) != 0U) {
            atomic_set(&rx_handle, chrc->value_handle);
        }
    }
    atomic_clear(&discovery_pending);
    k_sem_give(&dashboard_wake);
    return BT_GATT_ITER_STOP;
}

static void dashboard_run(void *a, void *b, void *c) {
    ARG_UNUSED(a);
    ARG_UNUSED(b);
    ARG_UNUSED(c);

    bt_addr_le_t target;
    if (bt_addr_le_from_str(STUDIOMAX_DASHBOARD_ADDR, STUDIOMAX_DASHBOARD_ADDR_TYPE, &target) != 0) {
        LOG_WRN("Dashboard disabled: set the SM-Dash BLE address");
        return;
    }

    struct bt_conn *peer = NULL; /* Only this worker owns the create reference. */
    int64_t next_connect = 0;
    int64_t next_discover = 0;
    int64_t last_tx = 0;
    int last_layer = -1;

    for (;;) {
        const int64_t now = k_uptime_get();
        if (peer == NULL) {
            if (now >= next_connect && right_half_ready()) {
                next_connect = now + 5000;
                const int err = bt_conn_le_create(&target, &create_params, &link_params, &peer);
                if (err != 0) {
                    peer = NULL;
                    LOG_DBG("Dashboard connection request: %d", err);
                }
            }
            (void)k_sem_take(&dashboard_wake, K_MSEC(250));
            continue;
        }

        struct bt_conn_info info;
        if (bt_conn_get_info(peer, &info) == 0) {
            if (info.state == BT_CONN_STATE_DISCONNECTED && !atomic_get(&discovery_pending)) {
                bt_conn_unref(peer);
                peer = NULL;
                atomic_clear(&rx_handle);
                next_discover = 0;
                last_layer = -1;
            } else if (info.state == BT_CONN_STATE_CONNECTED) {
                const uint16_t handle = (uint16_t)atomic_get(&rx_handle);
                if (handle == 0 && !atomic_get(&discovery_pending) && now >= next_discover) {
                    next_discover = now + 2000;
                    discover_params = (struct bt_gatt_discover_params){
                        .uuid = &rx_uuid.uuid,
                        .func = rx_discovered,
                        .start_handle = 0x0001,
                        .end_handle = 0xffff,
                        .type = BT_GATT_DISCOVER_CHARACTERISTIC,
                    };
                    atomic_set(&discovery_pending, 1);
                    const int err = bt_gatt_discover(peer, &discover_params);
                    if (err != 0) {
                        atomic_clear(&discovery_pending);
                        LOG_DBG("Dashboard GATT discovery request: %d", err);
                    }
                } else if (handle != 0) {
                    const uint8_t layer = zmk_keymap_highest_layer_active();
                    if (layer <= 5 && (layer != last_layer || now - last_tx >= 2000)) {
                        if (bt_gatt_write_without_response(peer, handle, &layer, sizeof(layer),
                                                           false) == 0) {
                            last_layer = layer;
                            last_tx = now;
                        }
                    }
                }
            }
        }
        /* Layer events wake this immediately. The timeout also handles
         * link state changes, retries, and the startup heartbeat for the Pi. */
        (void)k_sem_take(&dashboard_wake, K_MSEC(50));
    }
}

K_THREAD_DEFINE(studiomax_dashboard_worker, 2048, dashboard_run, NULL, NULL, NULL,
                K_PRIO_PREEMPT(10), 0, 2000);
