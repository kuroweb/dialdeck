#pragma once

#include "lvgl.h"
#include "summary.h"

// Color and icon of an agent state, shared by the Agents screen and the status bar: needs you red,
// working orange, idle grey.
lv_color_t agents_state_color(summary_state_t state);
const char *agents_state_icon(summary_state_t state);
