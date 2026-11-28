#include "widgets.h"

#include <string.h>

#include "theme.h"

#define BUTTON_WIDTH   92
#define BUTTON_HEIGHT  40
#define NOTICE_MS      1500

lv_obj_t *widget_title(lv_obj_t *scr, const char *text)
{
    lv_obj_t *title = lv_label_create(scr);
    lv_label_set_text(title, text);
    lv_obj_set_style_text_font(title, THEME_FONT_TITLE, 0);
    lv_obj_set_style_text_color(title, theme_text(), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, THEME_TITLE_Y);
    return title;
}

lv_obj_t *widget_hint(lv_obj_t *scr, const char *text)
{
    lv_obj_t *hint = lv_label_create(scr);
    lv_label_set_text(hint, text);
    lv_obj_set_style_text_font(hint, THEME_FONT_BODY, 0);
    lv_obj_set_style_text_color(hint, theme_text_muted(), 0);
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, THEME_HINT_Y);
    return hint;
}

lv_obj_t *widget_list(lv_obj_t *scr, int y)
{
    lv_obj_t *list = lv_obj_create(scr);
    lv_obj_remove_style_all(list);
    lv_obj_set_size(list, THEME_ROW_WIDTH, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, THEME_ROW_GAP, 0);
    lv_obj_set_event_bubble(list, true);
    lv_obj_align(list, LV_ALIGN_CENTER, 0, y);
    return list;
}

lv_obj_t *widget_row(lv_obj_t *list, const char *label, lv_obj_t **value,
                     lv_event_cb_t cb, lv_event_code_t code, void *user_data)
{
    lv_obj_t *row = lv_obj_create(list);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_PCT(100), THEME_ROW_HEIGHT);
    lv_obj_set_style_radius(row, THEME_ROW_HEIGHT / 2, 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(row, theme_button_dim(), 0);
    lv_obj_set_style_pad_hor(row, 18, 0);
    lv_obj_set_clickable(row, true);
    // Let the screen see the touch too, so a swipe that starts on a row still navigates.
    lv_obj_set_event_bubble(row, true);
    if (cb) {
        lv_obj_add_event_cb(row, cb, code, user_data);
    }

    lv_obj_t *name = lv_label_create(row);
    lv_label_set_text(name, label);
    lv_obj_set_style_text_font(name, THEME_FONT_BODY, 0);
    lv_obj_set_style_text_color(name, theme_text(), 0);
    lv_obj_align(name, LV_ALIGN_LEFT_MID, 0, 0);

    if (value) {
        *value = lv_label_create(row);
        lv_obj_set_style_text_font(*value, THEME_FONT_BODY, 0);
        lv_obj_set_style_text_color(*value, theme_text(), 0);
        lv_obj_align(*value, LV_ALIGN_RIGHT_MID, 0, 0);
    }
    return row;
}

void widget_row_set_selected(lv_obj_t *row, bool selected)
{
    lv_obj_set_style_bg_color(row, selected ? theme_accent() : theme_button_dim(), 0);
}

static void style_toggle(lv_obj_t *sw)
{
    lv_obj_set_size(sw, 44, 24);
    lv_obj_set_style_radius(sw, 12, LV_PART_MAIN);
    lv_obj_set_style_radius(sw, 12, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(sw, theme_button_dim(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(sw, theme_button_dim(), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(sw, theme_accent(), LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_set_style_radius(sw, LV_RADIUS_CIRCLE, LV_PART_KNOB);
    lv_obj_set_style_bg_color(sw, theme_text_muted(), LV_PART_KNOB);
    lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, LV_PART_KNOB);
    lv_obj_set_style_bg_color(sw, theme_text(), LV_PART_KNOB | LV_STATE_CHECKED);
    lv_obj_set_style_pad_all(sw, -3, LV_PART_KNOB);
}

lv_obj_t *widget_toggle_row(lv_obj_t *list, const char *label, lv_obj_t **toggle,
                            lv_event_cb_t cb, void *user_data)
{
    lv_obj_t *row = widget_row(list, label, NULL, cb, LV_EVENT_SHORT_CLICKED, user_data);

    // The whole row takes the tap; the switch only shows the state.
    lv_obj_t *sw = lv_switch_create(row);
    style_toggle(sw);
    lv_obj_set_clickable(sw, false);
    lv_obj_align(sw, LV_ALIGN_RIGHT_MID, 0, 0);
    if (toggle != NULL) {
        *toggle = sw;
    }
    return row;
}

void widget_toggle_set(lv_obj_t *toggle, bool on)
{
    if (on) {
        lv_obj_add_state(toggle, LV_STATE_CHECKED);
    } else {
        lv_obj_clear_state(toggle, LV_STATE_CHECKED);
    }
}

bool widget_toggle_get(lv_obj_t *toggle)
{
    return lv_obj_has_state(toggle, LV_STATE_CHECKED);
}

lv_obj_t *widget_button(lv_obj_t *parent, const char *text, bool accent, lv_event_cb_t cb, void *user_data)
{
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_set_size(btn, BUTTON_WIDTH, BUTTON_HEIGHT);
    lv_obj_set_style_radius(btn, BUTTON_HEIGHT / 2, 0);
    lv_obj_set_style_bg_color(btn, accent ? theme_accent() : theme_button(), 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_set_event_bubble(btn, true);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, user_data);

    lv_obj_t *label = lv_label_create(btn);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, THEME_FONT_BODY, 0);
    lv_obj_center(label);
    return btn;
}

lv_obj_t *widget_circle(lv_obj_t *parent, int diameter, lv_color_t color, lv_event_cb_t cb, void *user_data)
{
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_set_size(btn, diameter, diameter);
    lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(btn, color, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_set_style_border_color(btn, theme_text(), 0);
    // Let the screen see the touch too, so a swipe that starts on a circle still navigates.
    lv_obj_set_event_bubble(btn, true);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, user_data);

    lv_obj_t *label = lv_label_create(btn);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(label);
    return btn;
}

lv_obj_t *widget_button_row(lv_obj_t *scr, int y)
{
    lv_obj_t *row = lv_obj_create(scr);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, 10, 0);
    lv_obj_set_event_bubble(row, true);
    lv_obj_align(row, LV_ALIGN_CENTER, 0, y);
    return row;
}

lv_obj_t *widget_dots(lv_obj_t *parent, int count, lv_flex_flow_t flow)
{
    lv_obj_t *dots = lv_obj_create(parent);
    lv_obj_remove_style_all(dots);
    lv_obj_set_size(dots, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(dots, flow);
    lv_obj_set_style_pad_column(dots, 6, 0);
    lv_obj_set_style_pad_row(dots, 6, 0);
    // Not clickable, so a swipe that starts on the dots reaches the screen.
    lv_obj_set_clickable(dots, false);
    for (int i = 0; i < count; i++) {
        lv_obj_t *dot = lv_obj_create(dots);
        lv_obj_remove_style_all(dot);
        lv_obj_set_size(dot, 6, 6);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
        lv_obj_set_clickable(dot, false);
    }
    // Every row of pages wraps at its ends; a loop mark after the last dot says so.
    lv_obj_t *loop = lv_label_create(dots);
    lv_label_set_text(loop, LV_SYMBOL_LOOP);
    lv_obj_set_style_text_font(loop, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(loop, theme_button(), 0);
    lv_obj_set_style_flex_cross_place(dots, LV_FLEX_ALIGN_CENTER, 0);
    return dots;
}

void widget_dots_set(lv_obj_t *dots, int count, int active)
{
    const int all = (int)lv_obj_get_child_count(dots) - 1;   // the last child is the loop mark
    for (int i = 0; i < all; i++) {
        lv_obj_t *dot = lv_obj_get_child(dots, i);
        lv_obj_set_hidden(dot, i >= count);
        lv_obj_set_style_bg_color(dot, i == active ? theme_text() : theme_button(), 0);
    }
}

void widget_label_set_text(lv_obj_t *label, const char *text)
{
    if (strcmp(lv_label_get_text(label), text) != 0) {
        lv_label_set_text(label, text);
    }
}

static void on_notice_timer(lv_timer_t *timer)
{
    lv_obj_set_hidden(lv_timer_get_user_data(timer), true);
    lv_timer_pause(timer);
}

lv_obj_t *widget_notice(lv_obj_t *scr, int y)
{
    lv_obj_t *notice = lv_label_create(scr);
    lv_obj_set_style_text_font(notice, THEME_FONT_BODY, 0);
    lv_obj_set_style_text_color(notice, theme_text(), 0);
    lv_obj_set_style_text_align(notice, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_bg_color(notice, theme_danger(), 0);
    lv_obj_set_style_bg_opa(notice, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(notice, THEME_ROW_HEIGHT / 2, 0);
    lv_obj_set_style_pad_hor(notice, 16, 0);
    lv_obj_set_style_pad_ver(notice, 8, 0);
    lv_obj_set_clickable(notice, false);
    lv_obj_align(notice, LV_ALIGN_CENTER, 0, y);
    lv_obj_set_hidden(notice, true);

    lv_timer_t *timer = lv_timer_create(on_notice_timer, NOTICE_MS, notice);
    lv_timer_pause(timer);
    lv_obj_set_user_data(notice, timer);
    return notice;
}

void widget_notice_show(lv_obj_t *notice, const char *text)
{
    widget_label_set_text(notice, text);
    lv_obj_set_hidden(notice, false);
    lv_obj_move_foreground(notice);
    lv_timer_t *timer = lv_obj_get_user_data(notice);
    lv_timer_reset(timer);
    lv_timer_resume(timer);
}
