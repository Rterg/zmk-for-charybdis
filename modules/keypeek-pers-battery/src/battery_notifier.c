/*
 * KeyPeek-Pers battery notifier.
 *
 * Sends the battery level of every keyboard half to the host over Raw HID so
 * the KeyPeek-Pers overlay can show them. Packet format: see ../README.md.
 *
 * SPDX-License-Identifier: MIT
 */

#include <string.h>

#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>

#include <zmk/event_manager.h>
#include <zmk/events/battery_state_changed.h>

#if IS_ENABLED(CONFIG_ZMK_BATTERY_REPORTING)
#include <zmk/battery.h>
#endif

#include <raw_hid/events.h>

#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

/* Must stay clear of KeyPeek's own markers: 0xF1 (key), 0xF2 (Studio RPC), 0xFF (layers). */
#define PERS_BATTERY_MARKER 0xBA
#define PERS_BATTERY_TYPE_REQUEST 0x00
#define PERS_BATTERY_TYPE_LEVELS 0x01
#define PERS_BATTERY_UNKNOWN 0xFF

#if IS_ENABLED(CONFIG_ZMK_SPLIT_BLE_CENTRAL_BATTERY_LEVEL_FETCHING)
#define PERS_PERIPHERAL_COUNT CONFIG_ZMK_SPLIT_BLE_CENTRAL_PERIPHERALS
#else
#define PERS_PERIPHERAL_COUNT 0
#endif

#define PERS_HEADER_SIZE 4

BUILD_ASSERT(PERS_HEADER_SIZE + PERS_PERIPHERAL_COUNT <= CONFIG_RAW_HID_REPORT_SIZE,
             "Battery packet does not fit into one Raw HID report");

static uint8_t central_level = PERS_BATTERY_UNKNOWN;
static uint8_t peripheral_levels[MAX(PERS_PERIPHERAL_COUNT, 1)];
static uint8_t hid_buf[CONFIG_RAW_HID_REPORT_SIZE];

/* Sending happens on the system work queue, never in the context that raised the event. */
static void send_levels_work_cb(struct k_work *work) {
    ARG_UNUSED(work);

#if IS_ENABLED(CONFIG_ZMK_BATTERY_REPORTING)
    if (central_level == PERS_BATTERY_UNKNOWN) {
        uint8_t level = zmk_battery_state_of_charge();
        if (level > 0) {
            central_level = level;
        }
    }
#endif

    memset(hid_buf, 0, sizeof(hid_buf));
    hid_buf[0] = PERS_BATTERY_MARKER;
    hid_buf[1] = PERS_BATTERY_TYPE_LEVELS;
    hid_buf[2] = central_level;
    hid_buf[3] = PERS_PERIPHERAL_COUNT;
    for (int i = 0; i < PERS_PERIPHERAL_COUNT; i++) {
        hid_buf[PERS_HEADER_SIZE + i] = peripheral_levels[i];
    }

    raise_raw_hid_sent_event(
        (struct raw_hid_sent_event){.data = hid_buf, .length = sizeof(hid_buf)});
}

static K_WORK_DEFINE(send_levels_work, send_levels_work_cb);

static bool is_levels_request(const struct raw_hid_received_event *ev) {
    const uint8_t *data = ev->data;
    uint8_t length = ev->length;

    /* Some hosts keep the report id (0) in front of the payload. */
    if (length >= 3 && data[0] == 0x00 && data[1] == PERS_BATTERY_MARKER) {
        data++;
        length--;
    }

    return length >= 2 && data[0] == PERS_BATTERY_MARKER && data[1] == PERS_BATTERY_TYPE_REQUEST;
}

static int pers_battery_listener(const zmk_event_t *eh) {
#if IS_ENABLED(CONFIG_ZMK_BATTERY_REPORTING)
    const struct zmk_battery_state_changed *own = as_zmk_battery_state_changed(eh);
    if (own != NULL) {
        central_level = own->state_of_charge;
        k_work_submit(&send_levels_work);
        return ZMK_EV_EVENT_BUBBLE;
    }
#endif

#if IS_ENABLED(CONFIG_ZMK_SPLIT_BLE_CENTRAL_BATTERY_LEVEL_FETCHING)
    const struct zmk_peripheral_battery_state_changed *peripheral =
        as_zmk_peripheral_battery_state_changed(eh);
    if (peripheral != NULL) {
        if (peripheral->source < PERS_PERIPHERAL_COUNT) {
            peripheral_levels[peripheral->source] = peripheral->state_of_charge;
            k_work_submit(&send_levels_work);
        }
        return ZMK_EV_EVENT_BUBBLE;
    }
#endif

    const struct raw_hid_received_event *received = as_raw_hid_received_event(eh);
    if (received != NULL && is_levels_request(received)) {
        k_work_submit(&send_levels_work);
    }

    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(pers_battery_notifier, pers_battery_listener);
#if IS_ENABLED(CONFIG_ZMK_BATTERY_REPORTING)
ZMK_SUBSCRIPTION(pers_battery_notifier, zmk_battery_state_changed);
#endif
#if IS_ENABLED(CONFIG_ZMK_SPLIT_BLE_CENTRAL_BATTERY_LEVEL_FETCHING)
ZMK_SUBSCRIPTION(pers_battery_notifier, zmk_peripheral_battery_state_changed);
#endif
ZMK_SUBSCRIPTION(pers_battery_notifier, raw_hid_received_event);

static int pers_battery_init(void) {
    memset(peripheral_levels, PERS_BATTERY_UNKNOWN, sizeof(peripheral_levels));
    return 0;
}

SYS_INIT(pers_battery_init, APPLICATION, CONFIG_APPLICATION_INIT_PRIORITY);
