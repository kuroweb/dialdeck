#include "summary.h"

#include <string.h>

#include "config_service.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#define FLAG_REACHABLE  0x01

static summary_t s_summary;
static bool s_known;
static int64_t s_updated_us;
static SemaphoreHandle_t s_lock;
static void (*s_on_change)(void);

void summary_init(void)
{
    s_lock = xSemaphoreCreateMutex();
}

// [host count] then per host [flags][needs you][working][idle][name len][name].
bool summary_replace(const uint8_t *data, size_t len)
{
    const uint8_t *p = data;
    const uint8_t *end = data + len;
    summary_t parsed = { 0 };
    if (p >= end || *p > SUMMARY_HOSTS) {
        return false;
    }
    parsed.host_count = *p++;
    for (int i = 0; i < parsed.host_count; i++) {
        summary_host_t *host = &parsed.hosts[i];
        if (end - p < 1 + SUMMARY_STATES + 1) {
            return false;
        }
        host->reachable = (*p++ & FLAG_REACHABLE) != 0;
        memcpy(host->counts, p, SUMMARY_STATES);
        p += SUMMARY_STATES;
        const size_t name_len = *p++;
        if (name_len >= SUMMARY_NAME_LEN || p + name_len > end) {
            return false;
        }
        memcpy(host->name, p, name_len);
        p += name_len;
    }
    if (p != end) {
        return false;
    }

    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_summary = parsed;
    s_known = true;
    s_updated_us = esp_timer_get_time();
    xSemaphoreGive(s_lock);
    if (s_on_change) {
        s_on_change();
    }
    return true;
}

bool summary_get(summary_t *out)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    *out = s_summary;
    // The Mac app resends at least every minute while it runs; older values are from an app that
    // quit or hung.
    const bool known = s_known && esp_timer_get_time() - s_updated_us < CONFIG_SERVICE_FRESH_US;
    xSemaphoreGive(s_lock);
    if (!known) {
        memset(out, 0, sizeof(*out));
    }
    return known;
}

void summary_forget(void)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_known = false;
    xSemaphoreGive(s_lock);
}

int summary_total(const summary_t *summary, summary_state_t state)
{
    int total = 0;
    for (int i = 0; i < summary->host_count; i++) {
        total += summary->hosts[i].counts[state];
    }
    return total;
}

void summary_on_change(void (*callback)(void))
{
    s_on_change = callback;
}
