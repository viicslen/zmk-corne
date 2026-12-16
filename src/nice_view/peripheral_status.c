/*
 *
 * Copyright (c) 2023 The ZMK Contributors
 * SPDX-License-Identifier: MIT
 *
 */

#include <zephyr/kernel.h>

#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#include <zmk/battery.h>
#include <zmk/display.h>
#include <zmk/events/usb_conn_state_changed.h>
#include <zmk/event_manager.h>
#include <zmk/events/battery_state_changed.h>
#include <zmk/split/bluetooth/peripheral.h>
#include <zmk/events/split_peripheral_status_changed.h>
#include <zmk/usb.h>
#include <zmk/ble.h>
#include <zmk/activity.h>
#include <zmk/events/activity_state_changed.h>

#include "peripheral_status.h"

LV_IMG_DECLARE(robot_open);
LV_IMG_DECLARE(robot_blink);
LV_IMG_DECLARE(robot_left);
LV_IMG_DECLARE(robot_right);
LV_IMG_DECLARE(robot_lit);
LV_IMG_DECLARE(robot_sleep);
LV_IMG_DECLARE(robot_note);

static const struct robot_step idle_loop[] = {
    {&robot_open, 2500}, {&robot_blink, 150}, {&robot_open, 1800}, {&robot_left, 900},
    {&robot_open, 250},  {&robot_right, 900}, {&robot_open, 1500}, {&robot_lit, 200},
    {&robot_open, 200},  {&robot_lit, 200},   {&robot_open, 2200}, {&robot_blink, 120},
    {&robot_open, 140},  {&robot_blink, 120},
};

static const struct robot_step profile_blip[] = {
    {&robot_lit, 150}, {&robot_open, 150}, {&robot_lit, 150}, {&robot_open, 150}, {&robot_lit, 300},
};

static const struct robot_step encoder_note[] = {{&robot_note, 900}};

#define LIGHTING_SHOW_MS 3000

static sys_slist_t widgets = SYS_SLIST_STATIC_INIT(&widgets);

struct peripheral_status_state {
    bool connected;
};

static void draw_top(lv_obj_t *widget, lv_color_t cbuf[], const struct status_state *state) {
    lv_obj_t *canvas = lv_obj_get_child(widget, 0);

    lv_draw_label_dsc_t label_dsc;
    init_label_dsc(&label_dsc, LVGL_FOREGROUND, &lv_font_montserrat_16, LV_TEXT_ALIGN_RIGHT);
    lv_draw_rect_dsc_t rect_black_dsc;
    init_rect_dsc(&rect_black_dsc, LVGL_BACKGROUND);

    // Fill background
    lv_canvas_draw_rect(canvas, 0, 0, CANVAS_SIZE, CANVAS_SIZE, &rect_black_dsc);

    // Draw battery
    draw_battery(canvas, state);

    // Draw output status
    lv_canvas_draw_text(canvas, 0, 0, CANVAS_SIZE, &label_dsc,
                        state->connected ? LV_SYMBOL_WIFI : LV_SYMBOL_CLOSE);

    // Rotate canvas
    rotate_canvas(canvas, cbuf);
}

static void draw_bottom(struct zmk_widget_status *widget) {
    lv_obj_t *canvas = lv_obj_get_child(widget->obj, 2);
    const char *text = widget->lighting_until ? widget->lighting : widget->state.layer_name;

    lv_draw_label_dsc_t label_dsc;
    init_label_dsc(&label_dsc, LVGL_FOREGROUND, &lv_font_montserrat_14, LV_TEXT_ALIGN_CENTER);
    lv_draw_rect_dsc_t rect_black_dsc;
    init_rect_dsc(&rect_black_dsc, LVGL_BACKGROUND);

    lv_canvas_draw_rect(canvas, 0, 0, CANVAS_SIZE, CANVAS_SIZE, &rect_black_dsc);

    // The canvas hangs 18px off-screen, so after rotation only rows 0-49 are visible;
    // bottom-align the text there to sit on the screen's bottom edge.
    lv_point_t size;
    lv_txt_get_size(&size, text, label_dsc.font, label_dsc.letter_space,
                    label_dsc.line_space, CANVAS_SIZE, LV_TEXT_FLAG_NONE);
    lv_canvas_draw_text(canvas, 0, MAX(49 - size.y, 0), CANVAS_SIZE, &label_dsc, text);

    rotate_canvas(canvas, widget->cbuf_name);
}

static void set_battery_status(struct zmk_widget_status *widget,
                               struct battery_status_state state) {
#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
    widget->state.charging = state.usb_present;
#endif /* IS_ENABLED(CONFIG_USB_DEVICE_STACK) */

    widget->state.battery = state.level;

    draw_top(widget->obj, widget->cbuf, &widget->state);
}

static void battery_status_update_cb(struct battery_status_state state) {
    struct zmk_widget_status *widget;
    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) { set_battery_status(widget, state); }
}

static struct battery_status_state battery_status_get_state(const zmk_event_t *eh) {
    return (struct battery_status_state){
        .level = zmk_battery_state_of_charge(),
#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
        .usb_present = zmk_usb_is_powered(),
#endif /* IS_ENABLED(CONFIG_USB_DEVICE_STACK) */
    };
}

ZMK_DISPLAY_WIDGET_LISTENER(widget_battery_status, struct battery_status_state,
                            battery_status_update_cb, battery_status_get_state)

ZMK_SUBSCRIPTION(widget_battery_status, zmk_battery_state_changed);
#if IS_ENABLED(CONFIG_USB_DEVICE_STACK)
ZMK_SUBSCRIPTION(widget_battery_status, zmk_usb_conn_state_changed);
#endif /* IS_ENABLED(CONFIG_USB_DEVICE_STACK) */

static struct peripheral_status_state get_state(const zmk_event_t *_eh) {
    return (struct peripheral_status_state){.connected = zmk_split_bt_peripheral_is_connected()};
}

static void set_connection_status(struct zmk_widget_status *widget,
                                  struct peripheral_status_state state) {
    widget->state.connected = state.connected;
    if (!state.connected) {
        widget->state.layer_name[0] = '\0';
        draw_bottom(widget);
    }

    draw_top(widget->obj, widget->cbuf, &widget->state);
}

static void output_status_update_cb(struct peripheral_status_state state) {
    struct zmk_widget_status *widget;
    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) { set_connection_status(widget, state); }
}

ZMK_DISPLAY_WIDGET_LISTENER(widget_peripheral_status, struct peripheral_status_state,
                            output_status_update_cb, get_state)
ZMK_SUBSCRIPTION(widget_peripheral_status, zmk_split_peripheral_status_changed);

static void robot_show_step(struct zmk_widget_status *widget) {
    const struct robot_step *step = &widget->robot_seq[widget->robot_step];
    lv_img_set_src(widget->robot, step->img);
    lv_timer_set_period(widget->robot_timer, step->ms);
    lv_timer_reset(widget->robot_timer);
}

static void robot_play(struct zmk_widget_status *widget, const struct robot_step *seq,
                       size_t len) {
    widget->robot_seq = seq;
    widget->robot_seq_len = len;
    widget->robot_step = 0;
    robot_show_step(widget);
    lv_timer_resume(widget->robot_timer);
}

static void robot_sleep_now(struct zmk_widget_status *widget) {
    widget->robot_seq = idle_loop;
    lv_img_set_src(widget->robot, &robot_sleep);
    lv_timer_pause(widget->robot_timer);
}

static void robot_tick(lv_timer_t *timer) {
    struct zmk_widget_status *widget = timer->user_data;
    if (++widget->robot_step < widget->robot_seq_len) {
        robot_show_step(widget);
    } else if (widget->robot_idle) {
        robot_sleep_now(widget);
    } else {
        robot_play(widget, idle_loop, ARRAY_SIZE(idle_loop));
    }
}

// Only the left screen shows the name; here a new name just means a profile switch.
static void profile_name_update_cb(struct zmk_profile_name_changed state) {
    struct zmk_widget_status *widget;
    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) {
        if (state.offset == 0) {
            robot_play(widget, profile_blip, ARRAY_SIZE(profile_blip));
        }
    }
}

static struct zmk_profile_name_changed profile_name_get_state(const zmk_event_t *eh) {
    const struct zmk_profile_name_changed *ev = as_zmk_profile_name_changed(eh);
    return ev != NULL ? *ev : (struct zmk_profile_name_changed){0};
}

ZMK_DISPLAY_WIDGET_LISTENER(widget_profile_name, struct zmk_profile_name_changed,
                            profile_name_update_cb, profile_name_get_state)
ZMK_SUBSCRIPTION(widget_profile_name, zmk_profile_name_changed);

static void layer_name_update_cb(struct zmk_layer_name_changed state) {
    struct zmk_widget_status *widget;
    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) {
        memcpy(widget->state.layer_name, state.name, LAYER_NAME_LEN);
        widget->state.layer_name[LAYER_NAME_LEN - 1] = '\0';
        draw_bottom(widget);
    }
}

static struct zmk_layer_name_changed layer_name_get_state(const zmk_event_t *eh) {
    const struct zmk_layer_name_changed *ev = as_zmk_layer_name_changed(eh);
    return ev != NULL ? *ev : (struct zmk_layer_name_changed){0};
}

ZMK_DISPLAY_WIDGET_LISTENER(widget_layer_name, struct zmk_layer_name_changed,
                            layer_name_update_cb, layer_name_get_state)
ZMK_SUBSCRIPTION(widget_layer_name, zmk_layer_name_changed);

struct robot_activity_state {
    bool active;
};

// Asleep while this half is idle, so the screen stops redrawing on battery. Reactions still
// play, then it dozes off again.
static void robot_activity_update_cb(struct robot_activity_state state) {
    struct zmk_widget_status *widget;
    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) {
        widget->robot_idle = !state.active;
        if (state.active) {
            robot_play(widget, idle_loop, ARRAY_SIZE(idle_loop));
        } else if (widget->robot_seq == idle_loop) {
            robot_sleep_now(widget);
        }
    }
}

static struct robot_activity_state robot_activity_get_state(const zmk_event_t *eh) {
    return (struct robot_activity_state){.active = zmk_activity_get_state() == ZMK_ACTIVITY_ACTIVE};
}

ZMK_DISPLAY_WIDGET_LISTENER(widget_robot_activity, struct robot_activity_state,
                            robot_activity_update_cb, robot_activity_get_state)
ZMK_SUBSCRIPTION(widget_robot_activity, zmk_activity_state_changed);

static void encoder_update_cb(struct zmk_encoder_turned state) {
    struct zmk_widget_status *widget;
    SYS_SLIST_FOR_EACH_CONTAINER(&widgets, widget, node) {
        robot_play(widget, encoder_note, ARRAY_SIZE(encoder_note));
    }
}

static struct zmk_encoder_turned encoder_get_state(const zmk_event_t *eh) {
    const struct zmk_encoder_turned *ev = as_zmk_encoder_turned(eh);
    return ev != NULL ? *ev : (struct zmk_encoder_turned){0};
}

ZMK_DISPLAY_WIDGET_LISTENER(widget_encoder, struct zmk_encoder_turned, encoder_update_cb,
                            encoder_get_state)
ZMK_SUBSCRIPTION(widget_encoder, zmk_encoder_turned);

#if IS_ENABLED(CONFIG_ZMK_RGB_UNDERGLOW)
static const char *const effect_names[] = {"Solid", "Breathe", "Spectrum", "Swirl"};

// Underglow raises no event when it changes, so poll it. The display already ticks every few ms,
// so this adds no wakeups. On/off is skipped: idle auto-off flips it, and the LEDs show it anyway.
// ponytail: speed changes aren't shown; ZMK has no getter for it.
static void lighting_poll(lv_timer_t *timer) {
    struct zmk_widget_status *widget = timer->user_data;
    struct zmk_led_hsb hsb = zmk_rgb_underglow_calc_hue(0);
    int effect = zmk_rgb_underglow_calc_effect(0);
    int64_t now = k_uptime_get();
    char value[12] = "";

    if (effect != widget->lighting_effect || hsb.b != widget->lighting_hsb.b) {
        snprintf(value, sizeof(value), "Bri %d%%", hsb.b);
    } else if (hsb.s != widget->lighting_hsb.s) {
        snprintf(value, sizeof(value), "Sat %d%%", hsb.s);
    } else if (hsb.h != widget->lighting_hsb.h) {
        snprintf(value, sizeof(value), "Hue %d", hsb.h);
    }
    widget->lighting_effect = effect;
    widget->lighting_hsb = hsb;

    // Settings load restores the saved lighting shortly after boot; that isn't a user change.
    if (value[0] != '\0' && now > 5000) {
        snprintf(widget->lighting, sizeof(widget->lighting), "%s\n%s",
                 (size_t)effect < ARRAY_SIZE(effect_names) ? effect_names[effect] : "Lights", value);
        widget->lighting_until = now + LIGHTING_SHOW_MS;
        draw_bottom(widget);
    } else if (widget->lighting_until && now >= widget->lighting_until) {
        widget->lighting_until = 0;
        draw_bottom(widget);
    }
}
#endif

int zmk_widget_status_init(struct zmk_widget_status *widget, lv_obj_t *parent) {
    widget->obj = lv_obj_create(parent);
    lv_obj_set_size(widget->obj, 160, 68);
    lv_obj_t *top = lv_canvas_create(widget->obj);
    lv_obj_align(top, LV_ALIGN_TOP_RIGHT, 0, 0);
    lv_canvas_set_buffer(top, widget->cbuf, CANVAS_SIZE, CANVAS_SIZE, LV_IMG_CF_TRUE_COLOR);

    // Screen is 160x68 landscape, viewed rotated: status on top, robot, then the layer.
    widget->robot = lv_img_create(widget->obj);
    lv_obj_align(widget->robot, LV_ALIGN_TOP_LEFT, 50, 0);
    widget->robot_timer = lv_timer_create(robot_tick, 1000, widget);
    robot_play(widget, idle_loop, ARRAY_SIZE(idle_loop));

    lv_obj_t *name = lv_canvas_create(widget->obj);
    lv_obj_align(name, LV_ALIGN_TOP_LEFT, -18, 0);
    lv_canvas_set_buffer(name, widget->cbuf_name, CANVAS_SIZE, CANVAS_SIZE, LV_IMG_CF_TRUE_COLOR);

    sys_slist_append(&widgets, &widget->node);
    widget_battery_status_init();
    widget_peripheral_status_init();
    widget_profile_name_init();
    widget_layer_name_init();
    widget_robot_activity_init();
    widget_encoder_init();
#if IS_ENABLED(CONFIG_ZMK_RGB_UNDERGLOW)
    lv_timer_create(lighting_poll, 200, widget);
#endif

    return 0;
}

lv_obj_t *zmk_widget_status_obj(struct zmk_widget_status *widget) { return widget->obj; }
