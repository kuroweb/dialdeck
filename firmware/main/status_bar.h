#pragma once

#include "lvgl.h"

// Phone-style status bar at the top of a screen: Bluetooth (with the active host), battery, and
// how many Orca agents need the user or are working. Every screen gets one; all are refreshed together.
void status_bar_create(lv_obj_t *scr);

// Call with the LVGL lock held.
void status_bar_refresh(void);
