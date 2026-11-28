#include "usage.h"

#include <string.h>

#include "config_service.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static usage_t s_usage;
static bool s_known;
static int64_t s_updated_us;
static SemaphoreHandle_t s_lock;
static void (*s_on_change)(void);

void usage_init(void)
{
    s_lock = xSemaphoreCreateMutex();
}

// Read one length-prefixed string into `dst` (NUL-terminated, at most `cap` bytes with NUL).
static bool read_string(const uint8_t **p, const uint8_t *end, char *dst, size_t cap)
{
    if (*p >= end) {
        return false;
    }
    const size_t len = **p;
    (*p)++;
    if (len >= cap || *p + len > end) {
        return false;
    }
    memcpy(dst, *p, len);
    dst[len] = '\0';
    *p += len;
    return true;
}

// [provider count] then per provider [name len][name][window count] and per window
// [label len][label][percent][reset minutes LE16].
bool usage_replace(const uint8_t *data, size_t len)
{
    const uint8_t *p = data;
    const uint8_t *end = data + len;
    usage_t parsed = { 0 };
    if (p >= end || *p > USAGE_PROVIDERS) {
        return false;
    }
    parsed.count = *p++;
    for (int n = 0; n < parsed.count; n++) {
        usage_provider_t *provider = &parsed.providers[n];
        if (!read_string(&p, end, provider->name, sizeof(provider->name)) || p >= end ||
            *p > USAGE_WINDOWS) {
            return false;
        }
        provider->count = *p++;
        for (int i = 0; i < provider->count; i++) {
            usage_window_t *w = &provider->windows[i];
            if (!read_string(&p, end, w->label, sizeof(w->label)) || end - p < 3 ||
                (p[0] > 100 && p[0] != USAGE_UNKNOWN)) {
                return false;
            }
            w->percent = p[0];
            w->reset_minutes = p[1] | (p[2] << 8);
            p += 3;
        }
    }
    if (p != end) {
        return false;
    }

    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_usage = parsed;
    s_known = true;
    s_updated_us = esp_timer_get_time();
    xSemaphoreGive(s_lock);
    if (s_on_change) {
        s_on_change();
    }
    return true;
}

bool usage_get(usage_t *out)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    *out = s_usage;
    // The Mac app resends at least every minute while it runs; older values are from an app that
    // quit or hung.
    const bool known = s_known && esp_timer_get_time() - s_updated_us < CONFIG_SERVICE_FRESH_US;
    xSemaphoreGive(s_lock);
    if (!known) {
        memset(out, 0, sizeof(*out));
    }
    return known;
}

void usage_forget(void)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_known = false;
    xSemaphoreGive(s_lock);
}

void usage_on_change(void (*callback)(void))
{
    s_on_change = callback;
}
