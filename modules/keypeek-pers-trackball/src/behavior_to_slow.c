/*
 * KeyPeek-Pers "layer / slow trackball" key.
 *
 * Tap: switch to the layer, like &to. Hold: the trackball is slow until release. Slow mode
 * starts with the press itself and the host is told at once, so there is no wait. The
 * layer switches on release, or as soon as another key is pressed within the tapping term,
 * so fast typing is not affected.
 *
 * SPDX-License-Identifier: MIT
 */

#define DT_DRV_COMPAT keypeek_pers_behavior_to_slow

#include <zephyr/device.h>
#include <zephyr/kernel.h>

#include <drivers/behavior.h>
#include <zmk/behavior.h>
#include <zmk/event_manager.h>
#include <zmk/events/position_state_changed.h>
#include <zmk/keymap.h>

#include "trackball.h"

#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#if DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT)

#define TAPPING_TERM_MS DT_INST_PROP(0, tapping_term_ms)

static struct {
    bool held;
    uint32_t position;
    uint8_t layer;
    int64_t pressed_at;
} key;

static void finish(bool switch_layer) {
    key.held = false;
    pers_trackball_set_slow(false);
    pers_trackball_report();
    if (switch_layer) {
        zmk_keymap_layer_to(key.layer);
    }
}

static int on_pressed(struct zmk_behavior_binding *binding,
                      struct zmk_behavior_binding_event event) {
    key.held = true;
    key.position = event.position;
    key.layer = binding->param1;
    key.pressed_at = event.timestamp;
    pers_trackball_set_slow(true);
    pers_trackball_report();
    return ZMK_BEHAVIOR_OPAQUE;
}

static int on_released(struct zmk_behavior_binding *binding,
                       struct zmk_behavior_binding_event event) {
    if (key.held && key.position == event.position) {
        finish(event.timestamp - key.pressed_at < TAPPING_TERM_MS);
    }
    return ZMK_BEHAVIOR_OPAQUE;
}

/*
 * Modules are linked before ZMK's own sources, so this sees a key press before the keymap
 * does: the other key already acts on the new layer.
 */
static int other_key_listener(const zmk_event_t *eh) {
    const struct zmk_position_state_changed *ev = as_zmk_position_state_changed(eh);
    if (ev != NULL && ev->state && key.held && ev->position != key.position &&
        ev->timestamp - key.pressed_at < TAPPING_TERM_MS) {
        finish(true);
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(pers_to_slow, other_key_listener);
ZMK_SUBSCRIPTION(pers_to_slow, zmk_position_state_changed);

#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)

static const struct behavior_parameter_value_metadata param_values[] = {
    {
        .display_name = "Layer",
        .type = BEHAVIOR_PARAMETER_VALUE_TYPE_LAYER_ID,
    },
};

static const struct behavior_parameter_metadata_set param_metadata_set[] = {{
    .param1_values = param_values,
    .param1_values_len = ARRAY_SIZE(param_values),
}};

static const struct behavior_parameter_metadata metadata = {
    .sets_len = ARRAY_SIZE(param_metadata_set),
    .sets = param_metadata_set,
};

#endif

static const struct behavior_driver_api to_slow_driver_api = {
    .binding_pressed = on_pressed,
    .binding_released = on_released,
#if IS_ENABLED(CONFIG_ZMK_BEHAVIOR_METADATA)
    .parameter_metadata = &metadata,
#endif
};

BEHAVIOR_DT_INST_DEFINE(0, NULL, NULL, NULL, NULL, POST_KERNEL, CONFIG_KERNEL_INIT_PRIORITY_DEFAULT,
                        &to_slow_driver_api);

#endif /* DT_HAS_COMPAT_STATUS_OKAY(DT_DRV_COMPAT) */
