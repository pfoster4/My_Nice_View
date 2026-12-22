/* SPDX-License-Identifier: MIT */
#ifndef STUDIOMAX_DASHBOARD_PEER_H
#define STUDIOMAX_DASHBOARD_PEER_H

#include <stdbool.h>
#include <zephyr/bluetooth/addr.h>
#include <zephyr/bluetooth/conn.h>

/* Use the address of SM-Dash, NOT the USB debugger ID.
 * Leave the placeholder unchanged to keep the dashboard sender inactive.
 * Set the type to "public" only if the Pi reports that type. */
#define STUDIOMAX_DASHBOARD_ADDR "D7:BF:A4:88:6A:14"
#define STUDIOMAX_DASHBOARD_ADDR_TYPE "random"

static inline bool studiomax_is_dashboard_peer(const struct bt_conn *conn) {
    bt_addr_le_t target;
    return bt_addr_le_from_str(STUDIOMAX_DASHBOARD_ADDR, STUDIOMAX_DASHBOARD_ADDR_TYPE, &target) == 0 &&
           bt_addr_le_cmp(bt_conn_get_dst(conn), &target) == 0;
}

#endif
