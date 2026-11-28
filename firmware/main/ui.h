#pragma once

#include <stdbool.h>

#include "lvgl.h"

// Screens in the order a horizontal swipe walks through them, left to right.
typedef enum {
    UI_SCREEN_DECK,
    UI_SCREEN_HOME,
    UI_SCREEN_TOUCHPAD,
    UI_SCREEN_SETTINGS,
    UI_SCREEN_COUNT,
} ui_screen_t;

// Build all screens and show the home screen. Call with the LVGL lock held.
void ui_create(void);

ui_screen_t ui_active(void);

// True if a touch starting at p may be a horizontal swipe to the next screen rather than input
// for the touchpad, which only gives up the left and right edges.
bool ui_is_side_swipe_start(lv_point_t p);

// Feed knob detents to the active screen. Call with the LVGL lock held.
void ui_knob(int detents);
