// The whole screen is a touchpad; the knob scrolls the host (handled in main.c, since it sends
// with the touchpad's buttons). Only the left edge is left to the shell, for the swipe back to the
// other screens; an arrow marks it. With no host connected a touch shows a notice instead.
#include "ble_hid.h"
#include "screen.h"
#include "theme.h"
#include "touchpad.h"
#include "ui.h"
#include "widgets.h"

_Static_assert(UI_SCREEN_TOUCHPAD == UI_SCREEN_COUNT - 1, "the touchpad ends the row: only its left edge swipes");

static lv_obj_t *s_notice;

static void on_press(lv_event_t *e)
{
    LV_UNUSED(e);
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    if (ble_hid_state() != BLE_HID_STATE_CONNECTED && !ui_is_side_swipe_start(p)) {
        widget_notice_show(s_notice, "Not connected");
    }
}

static void edge_arrow(lv_obj_t *scr, const char *symbol, lv_align_t align, int x)
{
    lv_obj_t *arrow = lv_label_create(scr);
    lv_label_set_text(arrow, symbol);
    lv_obj_set_style_text_color(arrow, theme_button(), 0);
    lv_obj_align(arrow, align, x, 0);
}

static void create(lv_obj_t *scr)
{
    touchpad_attach(scr);

    // Outline of the touch area. Touches pass through to the screen.
    lv_obj_t *ring = lv_obj_create(scr);
    lv_obj_remove_style_all(ring);
    lv_obj_set_size(ring, 320, 320);
    lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(ring, 2, 0);
    lv_obj_set_style_border_color(ring, theme_button_dim(), 0);
    lv_obj_set_clickable(ring, false);
    lv_obj_center(ring);

    edge_arrow(scr, LV_SYMBOL_LEFT, LV_ALIGN_LEFT_MID, 10);

    lv_obj_t *label = lv_label_create(scr);
    lv_label_set_text(label, "Touchpad");
    lv_obj_set_style_text_font(label, THEME_FONT_TITLE, 0);
    lv_obj_set_style_text_color(label, theme_text_muted(), 0);
    lv_obj_center(label);

    s_notice = widget_notice(scr, 40);
    lv_obj_add_event_cb(scr, on_press, LV_EVENT_PRESSED, NULL);
}

const screen_def_t touchpad_screen = {
    .create = create,
    .owns_drag = true,
};
