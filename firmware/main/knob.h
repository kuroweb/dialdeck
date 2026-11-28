#pragma once

#include <stdbool.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// Start reading the knob. It is not an LVGL input device: main.c hands the detents to the screen.
void knob_init(void);

// Detents turned since the last call, for sending as scroll.
int knob_take_scroll(void);

// Give `task` a notification on every detent, so it can block instead of polling.
void knob_set_notify_task(TaskHandle_t task);

// Switch between edge interrupts while active and low-level wakeup while sleeping.
void knob_set_sleep_wakeup(bool enabled);
