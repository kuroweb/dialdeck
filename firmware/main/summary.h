#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// How many Orca agents each host has in each state, as last sent by the Mac app (see
// docs/config-protocol.md). The Mac app reads this Mac and every saved paired server.

#define SUMMARY_HOSTS     4
#define SUMMARY_NAME_LEN  32    // host name, UTF-8 bytes including NUL

// Order is also the wire order of the counts: what needs the user comes first.
typedef enum {
    SUMMARY_NEEDS_YOU,   // Orca "blocked" (a permission or trust prompt) or "waiting" (a question)
    SUMMARY_WORKING,
    SUMMARY_IDLE,        // Orca "done": open at its prompt
    SUMMARY_STATES,
} summary_state_t;

typedef struct {
    char name[SUMMARY_NAME_LEN];
    bool reachable;              // false when the Mac app could not read the host; counts are 0
    uint8_t counts[SUMMARY_STATES];
} summary_host_t;

typedef struct {
    int host_count;
    summary_host_t hosts[SUMMARY_HOSTS];
} summary_t;

// Call once before the BLE stack starts.
void summary_init(void);

// Replace the summary from the wire format. Returns false, changing nothing, if malformed.
bool summary_replace(const uint8_t *data, size_t len);

// Copy the current summary. Returns false, with an empty summary, before the Mac app has sent one,
// after summary_forget(), and when the last one is older than CONFIG_SERVICE_FRESH_US.
bool summary_get(summary_t *out);

// Drop the summary, e.g. when the host disconnects. Does not run the change callback.
void summary_forget(void);

// Agents in `state` over every host.
int summary_total(const summary_t *summary, summary_state_t state);

// Called after the summary changes, from the task that changed it.
void summary_on_change(void (*callback)(void));
