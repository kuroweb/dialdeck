// UI shell: owns the screens and switches between them. Each screen's content lives in its own
// module behind screen_def_t (screen.h). The rules are written up in docs/ui.md:
//
//   horizontal swipe   previous or next screen, as the dots at the bottom show
//   vertical swipe     the screen's own pages or list
//   knob               the screen's own value (page, volume, scroll, focus)
//   tap / long press   act / secondary action (on Agents a tap turns to the next page)
//
// The screens sit in one row and the ends do not wrap, so the dots read like a ruler. The one
// exception is a tap on the last page of Agents, which goes back to the first: a tap only moves forward.
#include "ui.h"

#include <stdlib.h>

#include "board.h"
#include "screen.h"
#include "status_bar.h"
#include "theme.h"
#include "widgets.h"

// On the touchpad only swipes that start within this distance of a side edge switch screens;
// anywhere else the finger moves the pointer.
#define EDGE_BAND        52
// Travel needed before a swipe counts.
#define SWIPE_MIN        50
#define ANIM_MS          200
#define TICK_MS          200

static const screen_def_t *const s_defs[UI_SCREEN_COUNT] = {
    [UI_SCREEN_SETTINGS] = &settings_screen,
    [UI_SCREEN_AGENTS] = &agents_screen,
    [UI_SCREEN_DECK] = &deck_screen,
    [UI_SCREEN_TOUCHPAD] = &touchpad_screen,
};

static lv_obj_t *s_screens[UI_SCREEN_COUNT];
static lv_timer_t *s_tick;
static ui_screen_t s_active;
static lv_point_t s_nav_start;

bool ui_is_side_swipe_start(lv_point_t p)
{
    // An edge at the end of the row leads nowhere, so the touchpad keeps it for the pointer.
    return (p.x < EDGE_BAND && s_active > 0) ||
           (p.x >= BOARD_LCD_H_RES - EDGE_BAND && s_active < UI_SCREEN_COUNT - 1);
}

ui_screen_t ui_active(void)
{
    return s_active;
}

static void show(ui_screen_t screen, lv_screen_load_anim_t anim)
{
    s_active = screen;
    if (s_defs[screen]->tick) {
        s_defs[screen]->tick();
    }
    lv_screen_load_anim(s_screens[screen], anim, ANIM_MS, 0, false);
}

static void switch_screen(int delta)
{
    const int target = (int)s_active + delta;
    if (target < 0 || target >= UI_SCREEN_COUNT) {
        return;
    }
    if (s_defs[s_active]->leave) {
        s_defs[s_active]->leave();
    }
    // A swipe to the left brings the next screen in from the right, and the other way around.
    show((ui_screen_t)target, delta > 0 ? LV_SCREEN_LOAD_ANIM_MOVE_LEFT : LV_SCREEN_LOAD_ANIM_MOVE_RIGHT);
}

// A swipe is not a tap. Resetting the pointer drops the click that would otherwise fire on the
// button the finger started on.
static void consume_swipe(void)
{
    lv_indev_t *indev = lv_indev_active();
    if (indev) {
        lv_indev_reset(indev, NULL);
    }
}

static void on_nav(lv_event_t *e)
{
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);

    if (lv_event_get_code(e) == LV_EVENT_PRESSED) {
        s_nav_start = p;
        return;
    }
    // LV_EVENT_RELEASED
    const int dx = p.x - s_nav_start.x;
    const int dy = p.y - s_nav_start.y;
    const int adx = abs(dx);
    const int ady = abs(dy);
    if (adx >= SWIPE_MIN && adx > ady) {
        if (s_active == UI_SCREEN_TOUCHPAD && !ui_is_side_swipe_start(s_nav_start)) {
            return;
        }
        consume_swipe();
        switch_screen(dx < 0 ? 1 : -1);
        return;
    }
    if (ady < SWIPE_MIN || s_defs[s_active]->owns_drag) {
        return;
    }
    consume_swipe();
    if (s_defs[s_active]->page) {
        s_defs[s_active]->page(dy < 0 ? 1 : -1);
    }
}

static lv_obj_t *screen_create(void)
{
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
    lv_obj_set_style_text_color(scr, theme_text(), 0);
    lv_obj_set_style_text_font(scr, THEME_FONT_BODY, 0);
    lv_obj_set_clickable(scr, true);
    lv_obj_set_scrollable(scr, false);
    lv_obj_add_event_cb(scr, on_nav, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(scr, on_nav, LV_EVENT_RELEASED, NULL);
    return scr;
}

// Where this screen sits in the row, at the bottom edge of every screen.
static void pager_create(lv_obj_t *scr, ui_screen_t index)
{
    lv_obj_t *dots = widget_dots(scr, UI_SCREEN_COUNT, LV_FLEX_FLOW_ROW);
    widget_dots_set(dots, UI_SCREEN_COUNT, index);
    lv_obj_align(dots, LV_ALIGN_BOTTOM_MID, 0, THEME_PAGER_Y);
}

static void tick(lv_timer_t *t)
{
    status_bar_refresh();
    if (s_defs[s_active]->tick) {
        s_defs[s_active]->tick();
    }
}

void ui_create(void)
{
    for (int i = 0; i < UI_SCREEN_COUNT; i++) {
        s_screens[i] = screen_create();
        s_defs[i]->create(s_screens[i]);
        status_bar_create(s_screens[i]);
        pager_create(s_screens[i], (ui_screen_t)i);
    }

    s_tick = lv_timer_create(tick, TICK_MS, NULL);
    status_bar_refresh();
    show(UI_SCREEN_AGENTS, LV_SCREEN_LOAD_ANIM_NONE);
}

void ui_knob(int detents)
{
    if (s_defs[s_active]->knob) {
        s_defs[s_active]->knob(detents);
    }
}

void ui_set_idle(bool idle)
{
    // Nothing to show while the panel sleeps. With this timer paused LVGL has none left to run,
    // so its task sleeps until a touch.
    if (idle) {
        lv_timer_pause(s_tick);
    } else {
        lv_timer_resume(s_tick);
        lv_timer_ready(s_tick);
    }
}
