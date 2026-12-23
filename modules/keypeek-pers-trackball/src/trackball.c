/*
 * KeyPeek-Pers trackball speed.
 *
 * An input processor behind the PMW3610 driver: the sensor always runs at
 * CONFIG_PMW3610_CPI and this scales its counts to the speed chosen in the KeyPeek-Pers
 * app. It also turns movement into scrolling on the scroll layers. Packet format: see
 * ../README.md.
 *
 * SPDX-License-Identifier: MIT
 */

#define DT_DRV_COMPAT keypeek_pers_input_processor_trackball

#include <string.h>

#include <zephyr/device.h>
#include <zephyr/dt-bindings/input/input-event-codes.h>
#include <zephyr/kernel.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/util.h>

#include <drivers/input_processor.h>
#include <zmk/event_manager.h>
#include <zmk/keymap.h>

#include <raw_hid/events.h>

#include "trackball.h"
#include "trackball_math.h"

#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

/* Must stay clear of 0xBA (battery), 0xF1 (key), 0xF2 (Studio RPC) and 0xFF (layers). */
#define PERS_TRACKBALL_MARKER 0xBB
#define PERS_TRACKBALL_TYPE_REQUEST 0x00
#define PERS_TRACKBALL_TYPE_STATE 0x01
#define PERS_TRACKBALL_TYPE_SET 0x02
#define PERS_TRACKBALL_SET_LENGTH 7

#define PERS_SENSOR_CPI CONFIG_PMW3610_CPI
#define PERS_POINTER_CPI_MIN 100
#define PERS_SCROLL_PERCENT_MIN 25
#define PERS_SCROLL_PERCENT_MAX 400
#define PERS_SLOW_PERCENT_MIN 10
#define PERS_SLOW_PERCENT_MAX 100

/* Collects a burst of slider changes into one flash write. */
#define PERS_SAVE_DELAY K_SECONDS(3)

BUILD_ASSERT(PERS_SENSOR_CPI >= PERS_SCROLL_REFERENCE_CPI &&
                 PERS_SENSOR_CPI % PERS_SCROLL_REFERENCE_CPI == 0,
             "CONFIG_PMW3610_CPI must be a multiple of 400");
BUILD_ASSERT(CONFIG_PMW3610_CPI_DIVIDOR == 1, "This module does the scaling");
BUILD_ASSERT(DT_NUM_INST_STATUS_OKAY(DT_DRV_COMPAT) == 1, "Only one trackball is supported");

/* Read by the input thread, written by the USB / Bluetooth threads. */
static atomic_t pointer_cpi = ATOMIC_INIT(400);
static atomic_t scroll_percent = ATOMIC_INIT(100);
static atomic_t slow_percent = ATOMIC_INIT(50);
static atomic_t slow_active = ATOMIC_INIT(0);

void pers_trackball_set_slow(bool slow) { atomic_set(&slow_active, slow); }

static void apply_speeds(uint16_t cpi, uint16_t scroll, uint8_t slow) {
    atomic_set(&pointer_cpi, CLAMP(cpi, PERS_POINTER_CPI_MIN, PERS_SENSOR_CPI));
    atomic_set(&scroll_percent, CLAMP(scroll, PERS_SCROLL_PERCENT_MIN, PERS_SCROLL_PERCENT_MAX));
    atomic_set(&slow_percent, CLAMP(slow, PERS_SLOW_PERCENT_MIN, PERS_SLOW_PERCENT_MAX));
}

/* --- Stored speeds ------------------------------------------------------------------ */

struct stored_speeds {
    uint16_t pointer_cpi;
    uint16_t scroll_percent;
    uint8_t slow_percent;
} __packed;

static int speeds_load_cb(const char *name, size_t len, settings_read_cb read_cb, void *cb_arg) {
    const char *next;
    if (!settings_name_steq(name, "speeds", &next) || next) {
        return -ENOENT;
    }
    struct stored_speeds stored;
    if (len != sizeof(stored)) {
        return -EINVAL;
    }
    int rc = read_cb(cb_arg, &stored, sizeof(stored));
    if (rc < 0) {
        return rc;
    }
    apply_speeds(stored.pointer_cpi, stored.scroll_percent, stored.slow_percent);
    return 0;
}

SETTINGS_STATIC_HANDLER_DEFINE(pers_trackball, "pers_tb", NULL, speeds_load_cb, NULL, NULL);

static void save_work_cb(struct k_work *work) {
    ARG_UNUSED(work);
    const struct stored_speeds stored = {
        .pointer_cpi = atomic_get(&pointer_cpi),
        .scroll_percent = atomic_get(&scroll_percent),
        .slow_percent = atomic_get(&slow_percent),
    };
    int err = settings_save_one("pers_tb/speeds", &stored, sizeof(stored));
    if (err) {
        LOG_ERR("Failed to store the trackball speeds: %d", err);
    }
}

static K_WORK_DELAYABLE_DEFINE(save_work, save_work_cb);

/* --- Host communication ------------------------------------------------------------- */

static uint8_t hid_buf[CONFIG_RAW_HID_REPORT_SIZE];

static void report_work_cb(struct k_work *work) {
    ARG_UNUSED(work);
    memset(hid_buf, 0, sizeof(hid_buf));
    hid_buf[0] = PERS_TRACKBALL_MARKER;
    hid_buf[1] = PERS_TRACKBALL_TYPE_STATE;
    sys_put_le16(atomic_get(&pointer_cpi), &hid_buf[2]);
    sys_put_le16(atomic_get(&scroll_percent), &hid_buf[4]);
    hid_buf[6] = atomic_get(&slow_percent);
    hid_buf[7] = atomic_get(&slow_active);
    sys_put_le16(PERS_SENSOR_CPI, &hid_buf[8]);

    raise_raw_hid_sent_event(
        (struct raw_hid_sent_event){.data = hid_buf, .length = sizeof(hid_buf)});
}

static K_WORK_DEFINE(report_work, report_work_cb);

void pers_trackball_report(void) { k_work_submit(&report_work); }

static int pers_trackball_hid_listener(const zmk_event_t *eh) {
    const struct raw_hid_received_event *received = as_raw_hid_received_event(eh);
    if (received == NULL) {
        return ZMK_EV_EVENT_BUBBLE;
    }

    const uint8_t *data = received->data;
    uint8_t length = received->length;
    /* Some hosts keep the report id (0) in front of the payload. */
    if (length >= 3 && data[0] == 0x00 && data[1] == PERS_TRACKBALL_MARKER) {
        data++;
        length--;
    }
    if (length < 2 || data[0] != PERS_TRACKBALL_MARKER) {
        return ZMK_EV_EVENT_BUBBLE;
    }

    if (data[1] == PERS_TRACKBALL_TYPE_SET && length >= PERS_TRACKBALL_SET_LENGTH) {
        apply_speeds(sys_get_le16(&data[2]), sys_get_le16(&data[4]), data[6]);
        k_work_reschedule(&save_work, PERS_SAVE_DELAY);
        pers_trackball_report();
    } else if (data[1] == PERS_TRACKBALL_TYPE_REQUEST) {
        pers_trackball_report();
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(pers_trackball_hid, pers_trackball_hid_listener);
ZMK_SUBSCRIPTION(pers_trackball_hid, raw_hid_received_event);

/* --- Input processor ---------------------------------------------------------------- */

static const uint8_t scroll_layers[] = DT_INST_PROP(0, scroll_layers);

static bool scrolling;
static int32_t remainder_x;
static int32_t remainder_y;
/* The X event of the current report moved the pointer. */
static bool moved_x;
static struct pers_scroll_state scroll_state;

static bool on_scroll_layer(void) {
    uint8_t layer = zmk_keymap_highest_layer_active();
    for (size_t i = 0; i < ARRAY_SIZE(scroll_layers); i++) {
        if (scroll_layers[i] == layer) {
            return true;
        }
    }
    return false;
}

static int handle_scroll(struct input_event *event, int32_t slow) {
    int32_t weight = pers_scroll_weight(event->value, atomic_get(&scroll_percent), slow);
    if (event->code == INPUT_REL_X) {
        scroll_state.x += weight;
        return ZMK_INPUT_PROC_STOP;
    }
    scroll_state.y += weight;

    int horizontal = 0;
    int32_t steps = pers_take_scroll_steps(&scroll_state, PERS_SENSOR_CPI, &horizontal);
    if (steps == 0) {
        return ZMK_INPUT_PROC_STOP;
    }
    /* Same directions as the driver: positive movement is a negative wheel step. */
    event->code = horizontal ? INPUT_REL_HWHEEL : INPUT_REL_WHEEL;
    event->value = -steps;
    return ZMK_INPUT_PROC_CONTINUE;
}

static int handle_pointer(struct input_event *event, int32_t slow) {
    bool is_x = event->code == INPUT_REL_X;
    event->value = pers_scale_pointer(event->value, atomic_get(&pointer_cpi), slow,
                                      PERS_SENSOR_CPI, is_x ? &remainder_x : &remainder_y);
    if (is_x) {
        moved_x = event->value != 0;
        return ZMK_INPUT_PROC_CONTINUE;
    }
    /* Y ends the report. Do not send one to the host when nothing moved. */
    return (event->value != 0 || moved_x) ? ZMK_INPUT_PROC_CONTINUE : ZMK_INPUT_PROC_STOP;
}

/* The driver reports X first and Y, with sync set, right after it. */
static int trackball_handle_event(const struct device *dev, struct input_event *event,
                                  uint32_t param1, uint32_t param2,
                                  struct zmk_input_processor_state *state) {
    if (event->type != INPUT_EV_REL ||
        (event->code != INPUT_REL_X && event->code != INPUT_REL_Y)) {
        return ZMK_INPUT_PROC_CONTINUE;
    }

    /* Decided once per report, on X, so both axes are treated alike. */
    if (event->code == INPUT_REL_X) {
        bool scroll_now = on_scroll_layer();
        if (scroll_now != scrolling) {
            scrolling = scroll_now;
            scroll_state = (struct pers_scroll_state){0};
            remainder_x = 0;
            remainder_y = 0;
        }
    }

    int32_t slow = atomic_get(&slow_active) ? atomic_get(&slow_percent) : 100;
    return scrolling ? handle_scroll(event, slow) : handle_pointer(event, slow);
}

static struct zmk_input_processor_driver_api trackball_driver_api = {
    .handle_event = trackball_handle_event,
};

DEVICE_DT_INST_DEFINE(0, NULL, NULL, NULL, NULL, POST_KERNEL, CONFIG_KERNEL_INIT_PRIORITY_DEFAULT,
                      &trackball_driver_api);
