// Building blocks shared by the screens, drawn with theme.h. A screen composes these rather than
// styling LVGL objects itself.
#pragma once

#include <stdbool.h>

#include "lvgl.h"

// Set a label's text only when it differs. LVGL redraws a label on every set, and the screens
// refresh some labels every 200 ms.
void widget_label_set_text(lv_obj_t *label, const char *text);

// Screen title at the top of a list screen.
lv_obj_t *widget_title(lv_obj_t *scr, const char *text);

// One line of help at the bottom of a screen.
lv_obj_t *widget_hint(lv_obj_t *scr, const char *text);

// Column of rows, centered on the screen (shifted down by `y`).
lv_obj_t *widget_list(lv_obj_t *scr, int y);

// Row of a list: a label on the left and an optional value on the right (`value` may be NULL).
// `cb` runs on `code` (e.g. LV_EVENT_CLICKED) with `user_data`.
lv_obj_t *widget_row(lv_obj_t *list, const char *label, lv_obj_t **value,
                     lv_event_cb_t cb, lv_event_code_t code, void *user_data);

// Mark a row as the selected or current one.
void widget_row_set_selected(lv_obj_t *row, bool selected);

// Row with a label and a switch on the right (`toggle` receives the switch). A tap on the row runs
// `cb` on LV_EVENT_SHORT_CLICKED; the switch does not flip itself, set it with widget_toggle_set().
lv_obj_t *widget_toggle_row(lv_obj_t *list, const char *label, lv_obj_t **toggle,
                            lv_event_cb_t cb, void *user_data);

void widget_toggle_set(lv_obj_t *toggle, bool on);
bool widget_toggle_get(lv_obj_t *toggle);

// Rounded button with a text label. `accent` draws it as the primary action.
lv_obj_t *widget_button(lv_obj_t *parent, const char *text, bool accent, lv_event_cb_t cb, void *user_data);

// Round button, used for items on a ring (see ring.h). Its label is the first child.
lv_obj_t *widget_circle(lv_obj_t *parent, int diameter, lv_color_t color, lv_event_cb_t cb, void *user_data);

// Horizontal group of buttons, centered on the screen (shifted down by `y`).
lv_obj_t *widget_button_row(lv_obj_t *scr, int y);

// A short message over the middle of the screen, hidden until widget_notice_show(). It takes no
// touches, so taps reach what is below.
lv_obj_t *widget_notice(lv_obj_t *scr, int y);

// Show `text` on the notice for a moment and a half; showing it again restarts the time.
void widget_notice_show(lv_obj_t *notice, const char *text);

// Page dots, `count` of them in a row (LV_FLEX_FLOW_ROW) or a column (LV_FLEX_FLOW_COLUMN). The
// direction is the swipe that moves between the pages, and a loop mark ends them: the pages wrap.
// Place the returned object yourself.
lv_obj_t *widget_dots(lv_obj_t *parent, int count, lv_flex_flow_t flow);

// Show the first `count` dots and light the one at `active`.
void widget_dots_set(lv_obj_t *dots, int count, int active);
