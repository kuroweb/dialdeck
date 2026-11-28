// The whole screen is a touchpad; the knob scrolls the host (handled in main.c, since it sends
// with the touchpad's buttons). Only the left and right edges are left to the shell, for the
// swipe to the next screen; arrows mark them.
#include "screen.h"
#include "theme.h"
#include "touchpad.h"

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
    edge_arrow(scr, LV_SYMBOL_RIGHT, LV_ALIGN_RIGHT_MID, -10);

    lv_obj_t *label = lv_label_create(scr);
    lv_label_set_text(label, "Touchpad");
    lv_obj_set_style_text_font(label, THEME_FONT_TITLE, 0);
    lv_obj_set_style_text_color(label, theme_text_muted(), 0);
    lv_obj_center(label);
}

const screen_def_t touchpad_screen = {
    .create = create,
    .owns_drag = true,
};
