/*
 * Copyright (c) 2023 The ZMK Contributors
 * SPDX-License-Identifier: MIT
 */

#include <lvgl.h>
#include <zephyr/logging/log.h>

#include "widgets/status.h"

LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#if IS_ENABLED(CONFIG_NICE_VIEW_WIDGET_STATUS) && !IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
static struct zmk_widget_status status_widget;
#endif

lv_obj_t *zmk_display_status_screen(void) {
    lv_obj_t *screen = lv_obj_create(NULL);

#if IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL)
    enum { TEXT_W = 64, TEXT_H = 20 };
    static lv_color_t text_buf[TEXT_W * TEXT_H];
    static lv_color_t rotated_buf[TEXT_W * TEXT_H];

    lv_obj_t *canvas = lv_canvas_create(screen);
    lv_canvas_set_buffer(canvas, text_buf, TEXT_W, TEXT_H, LV_IMG_CF_TRUE_COLOR);
    lv_canvas_fill_bg(canvas, lv_color_white(), LV_OPA_COVER);

    lv_draw_label_dsc_t text_style;
    lv_draw_label_dsc_init(&text_style);
    text_style.color = lv_color_black();
    text_style.align = LV_TEXT_ALIGN_CENTER;
    lv_canvas_draw_text(canvas, 0, 2, TEXT_W, &text_style, "HELLO");

    // Rotate the artwork 90 degrees counterclockwise.
    for (int y = 0; y < TEXT_H; ++y) {
        for (int x = 0; x < TEXT_W; ++x) {
            rotated_buf[(TEXT_W - 1 - x) * TEXT_H + y] = text_buf[y * TEXT_W + x];
        }
    }

    lv_canvas_set_buffer(canvas, rotated_buf, TEXT_H, TEXT_W, LV_IMG_CF_TRUE_COLOR);
    lv_obj_align(canvas, LV_ALIGN_CENTER, 0, 0);

#elif IS_ENABLED(CONFIG_NICE_VIEW_WIDGET_STATUS)
    zmk_widget_status_init(&status_widget, screen);
    lv_obj_align(zmk_widget_status_obj(&status_widget), LV_ALIGN_TOP_LEFT, 0, 0);
#endif

    return screen;
}
