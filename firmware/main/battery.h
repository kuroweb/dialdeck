#pragma once

#include <stdbool.h>

// Start sampling the battery voltage in the background. While the device runs on external power
// the CPU stays at full speed, out of automatic Light Sleep, so the USB port keeps working.
void battery_init(void);

// True while USB or a charger powers the device, which also charges the battery.
bool battery_charging(void);

// Remaining charge, 0-100, estimated from the voltage while running on the battery. While
// charging the voltage is the charger's, so the last value measured on battery is kept.
// -1 until the first reading on battery.
int battery_percent(void);

// At or below this the status bar and Settings show the level in red. The reference curve puts it at
// about 3.3 V; how long the device runs from there has not been measured.
#define BATTERY_LOW_PERCENT  10

// True when running on the battery at or below BATTERY_LOW_PERCENT.
bool battery_low(void);

// Latest averaged ADC voltage at the battery sense pin, multiplied by the divider.
// -1 until the first reading. On external power this is the charger output.
int battery_voltage_mv(void);
