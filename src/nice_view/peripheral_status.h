/*
 *
 * Copyright (c) 2023 The ZMK Contributors
 * SPDX-License-Identifier: MIT
 *
 */

#pragma once

#include <lvgl.h>
#include <zephyr/kernel.h>
#include <zmk/rgb_underglow.h>
#include "util.h"

struct robot_step {
    const lv_img_dsc_t *img;
    uint16_t ms;
};

struct zmk_widget_status {
    sys_snode_t node;
    lv_obj_t *obj;
    lv_obj_t *robot;
    lv_timer_t *robot_timer;
    const struct robot_step *robot_seq;
    uint8_t robot_seq_len;
    uint8_t robot_step;
    bool robot_idle;
    char lighting[24];
    int64_t lighting_until;
    int lighting_effect;
    struct zmk_led_hsb lighting_hsb;
    lv_color_t cbuf[CANVAS_SIZE * CANVAS_SIZE];
    lv_color_t cbuf_name[CANVAS_SIZE * CANVAS_SIZE];
    struct status_state state;
};

int zmk_widget_status_init(struct zmk_widget_status *widget, lv_obj_t *parent);
lv_obj_t *zmk_widget_status_obj(struct zmk_widget_status *widget);
