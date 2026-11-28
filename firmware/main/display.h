#pragma once

#include <stdbool.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"

// Bring up the ST77916 panel, CST816 touch and LVGL, and turn the backlight on.
lv_display_t *display_init(void);

// Enable automatic Light Sleep after the touch and knob wake inputs are configured.
void display_low_power_init(void);

// Backlight level, 1-100. Duty follows the percentage, so backlight current does too.
void display_set_brightness(int percent);

// Sleep the display and allow automatic Light Sleep after inactivity; zero disables both.
void display_set_sleep_timeout(int seconds);
void display_note_activity(void);
// Give `task` a notification when activity asks the sleeping panel to wake; it calls
// display_idle_check() to do so.
void display_set_wake_task(TaskHandle_t task);
void display_idle_check(void);
bool display_is_sleeping(void);
