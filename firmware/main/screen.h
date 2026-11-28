// What every screen provides to the UI shell (ui.c). The shell lays the screens out side by side,
// routes the knob and vertical swipes to the one shown, and refreshes it while it is shown.
#pragma once

#include "lvgl.h"

typedef struct {
    void (*create)(lv_obj_t *scr);
    void (*knob)(int detents);   // +1 per clockwise detent; NULL if the knob does nothing here
    void (*tick)(void);          // called every 200 ms while the screen is shown; may be NULL
    // Vertical swipe: +1 up (next page), -1 down. NULL leaves the swipe to the screen's own
    // scrollable content.
    void (*page)(int delta);
    void (*leave)(void);         // the screen is about to be swiped away; may be NULL
} screen_def_t;

extern const screen_def_t touchpad_screen;
extern const screen_def_t deck_screen;
extern const screen_def_t home_screen;
extern const screen_def_t settings_screen;
