#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// How much of each coding agent's plan is used, as last sent by the Mac app (see
// docs/config-protocol.md). The Mac app sends every provider enabled in usage_sources, in the
// order Claude, Codex, Cursor.

#define USAGE_NAME_LEN     16    // provider name, bytes including NUL
#define USAGE_LABEL_LEN    8     // window label such as "5h", bytes including NUL
#define USAGE_WINDOWS      2
#define USAGE_PROVIDERS    3
#define USAGE_UNKNOWN      0xFF        // percent not known
#define USAGE_NO_RESET     0xFFFF      // reset time not known

typedef struct {
    char label[USAGE_LABEL_LEN];
    uint8_t percent;          // 0-100, or USAGE_UNKNOWN
    uint16_t reset_minutes;   // minutes until the window resets when sent, or USAGE_NO_RESET
} usage_window_t;

typedef struct {
    char name[USAGE_NAME_LEN];
    int count;
    usage_window_t windows[USAGE_WINDOWS];
} usage_provider_t;

typedef struct {
    int count;   // 0 when every provider is turned off
    usage_provider_t providers[USAGE_PROVIDERS];
} usage_t;

// Call once before the BLE stack starts.
void usage_init(void);

// Replace the usage from the wire format. Returns false, changing nothing, if malformed.
bool usage_replace(const uint8_t *data, size_t len);

// Copy the current usage. Returns false, with no providers, before the Mac app has sent any, after
// usage_forget(), and when the last value is older than CONFIG_SERVICE_FRESH_US.
bool usage_get(usage_t *out);

// Drop the usage, e.g. when the host disconnects. Does not run the change callback.
void usage_forget(void);

// Called after the usage changes, from the task that changed it.
void usage_on_change(void (*callback)(void));
