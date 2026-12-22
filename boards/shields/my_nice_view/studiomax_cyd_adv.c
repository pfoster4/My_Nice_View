/*
 * SPDX-License-Identifier: MIT
 *
 * StudioMax CYD layer beacon. Build on the split central only.
 * Uses its own advertising set and keeps the split-connected guard.
 */
#include <stdbool.h>
#include <stdint.h>

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

#include <zmk/event_manager.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/keymap.h>

#include "studiomax_dashboard_peer.h"

LOG_MODULE_REGISTER(studiomax_cyd, LOG_LEVEL_INF);

enum { CYD_PROTOCOL_VERSION = 1, CYD_AD_TYPE = 0x21 };
#define CYD_UUID BT_UUID_128_ENCODE(0x1f61c23d, 0xf3d5, 0x4f56, 0xa853, 0x800b45d8ea42)

/* Use legacy-format nonconnectable advertisements, 500–600 ms. */
static const struct bt_le_adv_param cyd_params =
    BT_LE_ADV_PARAM_INIT(0, 320, 400, NULL);

static K_SEM_DEFINE(cyd_layer_changed, 0, 1);

static int cyd_layer_listener(const zmk_event_t *event) {
    ARG_UNUSED(event);
    k_sem_give(&cyd_layer_changed);
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(studiomax_cyd, cyd_layer_listener);
ZMK_SUBSCRIPTION(studiomax_cyd, zmk_layer_state_changed);

static int cyd_set_layer(struct bt_le_ext_adv *adv, uint8_t layer) {
    const uint8_t payload[] = { CYD_UUID, CYD_PROTOCOL_VERSION, layer };
    BUILD_ASSERT(sizeof(payload) == 18, "Unexpected CYD service-data length");
    const struct bt_data ad[] = {
        BT_DATA_BYTES(BT_DATA_FLAGS, BT_LE_AD_NO_BREDR),
        BT_DATA(CYD_AD_TYPE, payload, sizeof(payload)),
    };
    return bt_le_ext_adv_set_data(adv, ad, ARRAY_SIZE(ad), NULL, 0);
}

static void cyd_check_split_peer(struct bt_conn *conn, void *user_data) {
    bool *connected = user_data;
    struct bt_conn_info info;

if (bt_conn_get_info(conn, &info) == 0 &&
    info.role == BT_CONN_ROLE_CENTRAL &&
    info.state == BT_CONN_STATE_CONNECTED &&
    !studiomax_is_dashboard_peer(conn)) {
    *connected = true;
}
}

static bool cyd_split_connected(void) {
    bool connected = false;
    bt_conn_foreach(BT_CONN_TYPE_LE, cyd_check_split_peer, &connected);
    return connected;
}

static void cyd_run(void *a, void *b, void *c) {
    ARG_UNUSED(a);
    ARG_UNUSED(b);
    ARG_UNUSED(c);
    struct bt_le_ext_adv *adv = NULL;
    bool started = false;
    uint8_t published_layer = UINT8_MAX;
    int last_error = 0;

    for (;;) {
        /* ZMK owns Bluetooth initialization and loading the saved identity. */
        bt_addr_le_t identity;
        size_t identities = 1;
        bt_id_get(&identity, &identities);
        if (identities == 0) {
            k_sleep(K_SECONDS(1));
            continue;
        }

        if (!cyd_split_connected()) {
            if (started) {
                const int err = bt_le_ext_adv_stop(adv);
                if (err == 0) {
                    started = false;
                    last_error = 0;
                } else if (err != last_error) {
                    LOG_WRN("CYD advertising stop failed: %d", err);
                    last_error = err;
                }
            }

            k_sleep(K_MSEC(250));
            continue;
        }

        /* Send the highest active ZMK layer, not only 0 or 2. Releasing a
         * momentary layer restores the next active layer on both CYDs. */
        const uint8_t layer = zmk_keymap_highest_layer_active();
        const char *step = "create";
        int err = 0;
        if (adv == NULL) {
            struct bt_le_ext_adv *created = NULL;
            err = bt_le_ext_adv_create(&cyd_params, NULL, &created);
            if (err == 0) {
                adv = created;
            }
        }
        if (err == 0 && layer != published_layer) {
            step = "set data";
            err = cyd_set_layer(adv, layer);
            if (err == 0) {
                published_layer = layer;
            }
        }
        if (err == 0 && !started) {
            step = "start";
            err = bt_le_ext_adv_start(adv, BT_LE_EXT_ADV_START_DEFAULT);
            if (err == 0) {
                started = true;
                LOG_INF("StudioMax CYD layer advertising started");
            }
        }

        if (err != 0) {
            if (err != last_error) {
                LOG_WRN("CYD advertising %s failed: %d", step, err);
            }
            last_error = err;
            k_sleep(K_SECONDS(1));
        } else {
            last_error = 0;
            /* The controller repeats the payload; only update it on change. */
            (void)k_sem_take(&cyd_layer_changed, K_MSEC(250));
        }
    }
}

K_THREAD_DEFINE(studiomax_cyd_thread, 1536, cyd_run, NULL, NULL, NULL,
                K_PRIO_PREEMPT(10), 0, 2000);
