#pragma once

#include <stdbool.h>

// The Mac app writes the summary and the usage at least once a minute while it runs (protocol 9).
// Values older than this are treated as gone: the app quit, hung, or lost the device.
#define CONFIG_SERVICE_FRESH_US  (150LL * 1000 * 1000)

// GATT service the Mac app uses to read and change the deck button assignments and settings,
// and to send the Orca agent summary and plan usage to the device.
// Register after the HID service and before the NimBLE host starts. See docs/config-protocol.md.
void config_service_register(void);

// Tell the Mac app the usage-source mask changed on the device. Returns false when no host is connected.
bool config_service_notify_usage_sources(void);

// The link to the host went away: forget what its Mac app sent. Takes no LVGL lock; the screens
// pick the change up on their next refresh.
void config_service_link_lost(void);
