// The Agents screen: pages stacked top to bottom, turned by the knob, a vertical swipe or a tap,
// with a column of page dots on the right. The first page sums up the Orca agents of every host the Mac
// app reads, by state; each following page shows one coding agent's plan usage. Both draw a gauge
// open at the bottom, where the shell's screen dots sit.
#include "agents_screen.h"

#include <stdio.h>
#include <string.h>

#include "ble_hid.h"
#include "board.h"
#include "esp_lvgl_port.h"
#include "font_ja.h"
#include "ring.h"
#include "screen.h"
#include "theme.h"
#include "usage.h"
#include "widgets.h"

#define PAGES          (1 + USAGE_PROVIDERS)
#define GAUGE_SIZE     300
#define GAUGE_WIDTH    12
#define GAUGE_SWEEP    270   // degrees, clockwise from bottom left; the gap is at the bottom
#define GAUGE_START    135   // LVGL measures from 3 o'clock
#define SEGMENT_GAP    3     // degrees between the summary's segments
#define HOST_ROWS      3
#define FONT_NUMBER    (&lv_font_montserrat_40)
#define PAGER_X        (-6)  // from the right edge, between the gauge and the rim
#define TAP_EDGE       36    // the status bar and the screen dots: a tap there does nothing

static lv_obj_t *s_pages[PAGES];
static lv_obj_t *s_pager;
static int s_page;
static int s_page_count = 1;
// What the last refresh showed, so the tick redraws only when it changes.
static bool s_summary_known;
static bool s_usage_known;
static ble_hid_state_t s_state;
static int s_host;

// Summary
static lv_obj_t *s_segments[SUMMARY_STATES];
static lv_obj_t *s_counts[SUMMARY_STATES];
static lv_obj_t *s_count_names[SUMMARY_STATES];
static lv_obj_t *s_host_rows[HOST_ROWS];
static lv_obj_t *s_summary_note;

// Usage, per page
typedef struct {
    lv_obj_t *name;
    lv_obj_t *arcs[USAGE_WINDOWS];
    lv_obj_t *blocks[USAGE_WINDOWS];
    lv_obj_t *labels[USAGE_WINDOWS];
    lv_obj_t *values[USAGE_WINDOWS];
    lv_obj_t *resets[USAGE_WINDOWS];
} usage_page_t;

static usage_page_t s_usage[USAGE_PROVIDERS];

lv_color_t agents_state_color(summary_state_t state)
{
    switch (state) {
    case SUMMARY_NEEDS_YOU: return theme_danger();
    case SUMMARY_WORKING: return theme_busy();
    default: return theme_text_muted();
    }
}

const char *agents_state_icon(summary_state_t state)
{
    switch (state) {
    case SUMMARY_NEEDS_YOU: return LV_SYMBOL_WARNING;
    case SUMMARY_WORKING: return LV_SYMBOL_REFRESH;
    default: return LV_SYMBOL_BULLET;
    }
}

static const char *state_name(summary_state_t state)
{
    static const char *const names[] = { "Needs you", "Working", "Idle" };
    return names[state];
}

static lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, lv_color_t color)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, color, 0);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    return l;
}

// A transparent full-screen layer for one page. Not clickable, so swipes reach the screen.
static lv_obj_t *page_create(lv_obj_t *scr)
{
    lv_obj_t *page = lv_obj_create(scr);
    lv_obj_remove_style_all(page);
    lv_obj_set_size(page, LV_PCT(100), LV_PCT(100));
    lv_obj_set_clickable(page, false);
    lv_obj_set_scrollable(page, false);
    return page;
}

// `track` draws the full sweep dimmed behind the value; without it only the value shows.
static lv_obj_t *gauge_create(lv_obj_t *parent, int size, bool track)
{
    lv_obj_t *arc = lv_arc_create(parent);
    lv_obj_set_size(arc, size, size);
    ring_place_center(arc);
    lv_arc_set_rotation(arc, GAUGE_START);
    lv_arc_set_bg_angles(arc, 0, GAUGE_SWEEP);
    lv_arc_set_range(arc, 0, 100);
    lv_arc_set_value(arc, 0);
    lv_obj_remove_style(arc, NULL, LV_PART_KNOB);
    lv_obj_set_clickable(arc, false);
    lv_obj_set_style_arc_width(arc, GAUGE_WIDTH, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc, GAUGE_WIDTH, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(arc, theme_button_dim(), LV_PART_MAIN);
    lv_obj_set_style_arc_opa(arc, track ? LV_OPA_COVER : LV_OPA_TRANSP, LV_PART_MAIN);
    return arc;
}

// Summary page

static void summary_create(lv_obj_t *page)
{
    gauge_create(page, GAUGE_SIZE, true);
    for (int i = 0; i < SUMMARY_STATES; i++) {
        // Segments draw only their indicator, placed by angle on top of the track.
        s_segments[i] = gauge_create(page, GAUGE_SIZE, false);
        lv_obj_set_style_arc_color(s_segments[i], agents_state_color(i), LV_PART_INDICATOR);
        lv_obj_set_style_arc_rounded(s_segments[i], false, LV_PART_INDICATOR);
    }

    lv_obj_t *title = label(page, THEME_FONT_TITLE, theme_text());
    lv_label_set_text(title, "Agents");
    lv_obj_align(title, LV_ALIGN_CENTER, 0, RING_OFFSET_Y - 96);

    for (int i = 0; i < SUMMARY_STATES; i++) {
        const int x = (i - 1) * 92;
        s_counts[i] = label(page, FONT_NUMBER, agents_state_color(i));
        lv_obj_align(s_counts[i], LV_ALIGN_CENTER, x, RING_OFFSET_Y - 38);
        s_count_names[i] = label(page, THEME_FONT_BODY, theme_text_muted());
        lv_label_set_text(s_count_names[i], state_name(i));
        lv_obj_align(s_count_names[i], LV_ALIGN_CENTER, x, RING_OFFSET_Y - 6);
    }

    for (int i = 0; i < HOST_ROWS; i++) {
        s_host_rows[i] = label(page, font_ja(), theme_text_muted());
        lv_label_set_long_mode(s_host_rows[i], LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_width(s_host_rows[i], 210);
        lv_obj_align(s_host_rows[i], LV_ALIGN_CENTER, 0, RING_OFFSET_Y + 34 + i * 22);
    }
    s_summary_note = label(page, THEME_FONT_BODY, theme_text_muted());
    lv_obj_align(s_summary_note, LV_ALIGN_CENTER, 0, RING_OFFSET_Y + 50);
}

// One segment per state with agents, sized by its share and drawn in its color.
static void place_segments(const int totals[SUMMARY_STATES], int all)
{
    int used = 0;
    for (int i = 0; i < SUMMARY_STATES; i++) {
        used += totals[i] > 0;
    }
    const int gap = used > 1 ? SEGMENT_GAP : 0;
    const int room = GAUGE_SWEEP - (used > 1 ? (used - 1) * gap : 0);
    int before = 0;   // agents in the segments already placed
    int placed = 0;
    for (int i = 0; i < SUMMARY_STATES; i++) {
        lv_obj_set_hidden(s_segments[i], totals[i] == 0);
        if (totals[i] == 0) {
            continue;
        }
        const int start = room * before / all + placed * gap;
        before += totals[i];
        const int end = room * before / all + placed * gap;
        placed++;
        lv_arc_set_angles(s_segments[i], start, end);
    }
}

static void refresh_summary(void)
{
    summary_t summary;
    const bool known = summary_get(&summary);
    s_summary_known = known;
    s_state = ble_hid_state();
    s_host = ble_hid_host();
    int totals[SUMMARY_STATES];
    int all = 0;
    char text[64];
    for (int i = 0; i < SUMMARY_STATES; i++) {
        totals[i] = summary_total(&summary, i);
        all += totals[i];
        if (known) {
            snprintf(text, sizeof(text), "%d", totals[i]);
        } else {
            strlcpy(text, "-", sizeof(text));
        }
        lv_label_set_text(s_counts[i], text);
        // A zero is not worth the state's color.
        lv_obj_set_style_text_color(s_counts[i], totals[i] > 0 ? agents_state_color(i) : theme_button(), 0);
    }
    place_segments(totals, all);

    // One row per host: its name, then its agents by state. A host that did not answer says so.
    const bool several = summary.host_count > 1;
    for (int i = 0; i < HOST_ROWS; i++) {
        const bool used = several && i < summary.host_count;
        lv_obj_set_hidden(s_host_rows[i], !used);
        if (!used) {
            continue;
        }
        const summary_host_t *host = &summary.hosts[i];
        if (!host->reachable) {
            snprintf(text, sizeof(text), "%s  not answering", host->name);
            lv_obj_set_style_text_color(s_host_rows[i], theme_warning(), 0);
        } else {
            snprintf(text, sizeof(text), "%s  %d / %d / %d", host->name, host->counts[SUMMARY_NEEDS_YOU],
                     host->counts[SUMMARY_WORKING], host->counts[SUMMARY_IDLE]);
            lv_obj_set_style_text_color(s_host_rows[i], host->counts[SUMMARY_NEEDS_YOU] > 0 ? theme_text()
                                                                                         : theme_text_muted(), 0);
        }
        lv_label_set_text(s_host_rows[i], text);
    }

    // Before the first pairing the device waits in pairing mode, so say what to do there.
    char pairing[72];
    snprintf(pairing, sizeof(pairing), "Pairing as host %d:\nconnect from the host's\nBluetooth settings", s_host + 1);
    const char *note = s_state == BLE_HID_STATE_PAIRING ? pairing
                       : s_state != BLE_HID_STATE_CONNECTED ? "Not connected"
                       : !known ? "Waiting for\nthe DialDeck app"
                       : summary.host_count == 1 && !summary.hosts[0].reachable ? "Orca is not answering"
                       : all == 0 && !several ? "No agents"
                       : "";
    lv_label_set_text(s_summary_note, note);
}

// Usage pages

static lv_color_t usage_color(int percent)
{
    return percent >= 90 ? theme_danger() : percent >= 70 ? theme_warning() : theme_accent_text();
}

// "45m" and "3h 20m" within a few hours, whole hours up to a week (a weekly limit reads as hours
// left), days beyond.
static void format_reset(char *buf, size_t len, int minutes)
{
    if (minutes < 60) {
        snprintf(buf, len, LV_SYMBOL_REFRESH " %dm", minutes);
    } else if (minutes < 10 * 60) {
        snprintf(buf, len, LV_SYMBOL_REFRESH " %dh %dm", minutes / 60, minutes % 60);
    } else if (minutes <= 7 * 24 * 60) {
        snprintf(buf, len, LV_SYMBOL_REFRESH " %dh", minutes / 60);
    } else {
        snprintf(buf, len, LV_SYMBOL_REFRESH " %dd", minutes / (24 * 60));
    }
}

static void usage_page_create(lv_obj_t *page, usage_page_t *u)
{
    // The first window is the outer gauge, the second the inner one.
    for (int i = 0; i < USAGE_WINDOWS; i++) {
        u->arcs[i] = gauge_create(page, GAUGE_SIZE - i * 2 * (GAUGE_WIDTH + 6), true);
    }

    u->name = label(page, THEME_FONT_TITLE, theme_text());
    lv_obj_align(u->name, LV_ALIGN_CENTER, 0, RING_OFFSET_Y - 96);

    for (int i = 0; i < USAGE_WINDOWS; i++) {
        lv_obj_t *block = lv_obj_create(page);
        lv_obj_remove_style_all(block);
        lv_obj_set_size(block, 200, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(block, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(block, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_clickable(block, false);
        u->blocks[i] = block;
        u->labels[i] = label(block, THEME_FONT_BODY, theme_text_muted());
        u->values[i] = label(block, FONT_NUMBER, theme_text());
        u->resets[i] = label(block, THEME_FONT_BODY, theme_text_muted());
    }
}

static void refresh_usage_page(usage_page_t *u, const usage_provider_t *provider)
{
    char text[32];
    lv_label_set_text(u->name, provider->name);
    for (int i = 0; i < USAGE_WINDOWS; i++) {
        const bool used = i < provider->count;
        lv_obj_set_hidden(u->arcs[i], !used);
        lv_obj_set_hidden(u->blocks[i], !used);
        if (!used) {
            continue;
        }
        const usage_window_t *w = &provider->windows[i];
        const bool known = w->percent != USAGE_UNKNOWN;
        const int percent = known ? w->percent : 0;
        lv_arc_set_value(u->arcs[i], percent);
        lv_obj_set_style_arc_color(u->arcs[i], usage_color(percent), LV_PART_INDICATOR);

        lv_label_set_text(u->labels[i], w->label);
        if (known) {
            snprintf(text, sizeof(text), "%d%%", percent);
        } else {
            strlcpy(text, "--", sizeof(text));
        }
        lv_label_set_text(u->values[i], text);
        lv_obj_set_style_text_color(u->values[i], known ? usage_color(percent) : theme_text_muted(), 0);
        if (w->reset_minutes != USAGE_NO_RESET) {
            format_reset(text, sizeof(text), w->reset_minutes);
        } else {
            text[0] = '\0';
        }
        lv_label_set_text(u->resets[i], text);
    }
    // One window sits in the middle; two stack above and below it.
    if (provider->count == 1) {
        lv_obj_align(u->blocks[0], LV_ALIGN_CENTER, 0, RING_OFFSET_Y);
    } else {
        lv_obj_align(u->blocks[0], LV_ALIGN_CENTER, 0, RING_OFFSET_Y - 36);
        lv_obj_align(u->blocks[1], LV_ALIGN_CENTER, 0, RING_OFFSET_Y + 52);
    }
}

// Pages

static void refresh_pages(void)
{
    usage_t usage;
    s_usage_known = usage_get(&usage);
    for (int i = 0; i < usage.count; i++) {
        refresh_usage_page(&s_usage[i], &usage.providers[i]);
    }
    s_page_count = 1 + usage.count;
    if (s_page >= s_page_count) {
        s_page = s_page_count - 1;
    }
    for (int i = 0; i < PAGES; i++) {
        lv_obj_set_hidden(s_pages[i], i != s_page);
    }

    lv_obj_set_hidden(s_pager, s_page_count < 2);
    widget_dots_set(s_pager, s_page_count, s_page);
}

// Run on the NimBLE host task when the Mac app sends new values.
static void on_summary_change(void)
{
    lvgl_port_lock(0);
    refresh_summary();
    lvgl_port_unlock();
}

static void on_usage_change(void)
{
    lvgl_port_lock(0);
    refresh_pages();
    lvgl_port_unlock();
}

static void on_tap(lv_event_t *e);

static void agents_create(lv_obj_t *scr)
{
    s_pages[0] = page_create(scr);
    summary_create(s_pages[0]);
    for (int i = 0; i < USAGE_PROVIDERS; i++) {
        s_pages[1 + i] = page_create(scr);
        usage_page_create(s_pages[1 + i], &s_usage[i]);
    }

    // A column of dots, one per page: the pages are stacked, so a vertical swipe turns them.
    s_pager = widget_dots(scr, PAGES, LV_FLEX_FLOW_COLUMN);
    lv_obj_align(s_pager, LV_ALIGN_RIGHT_MID, PAGER_X, RING_OFFSET_Y);

    // The Mac app may have sent values before the UI existed.
    refresh_summary();
    refresh_pages();
    summary_on_change(on_summary_change);
    usage_on_change(on_usage_change);

    // The pages are not clickable, so a tap anywhere lands on the screen. A swipe resets the
    // pointer (ui.c), so it never ends as a tap.
    lv_obj_add_event_cb(scr, on_tap, LV_EVENT_SHORT_CLICKED, NULL);
}

// Stops at the first and the last page, like the dots.
static void agents_page(int delta)
{
    const int page = s_page + delta;
    if (page < 0 || page >= s_page_count) {
        return;
    }
    s_page = page;
    refresh_pages();
}

static void agents_knob(int detents)
{
    agents_page(detents > 0 ? 1 : -1);
}

// A tap only moves forward, so on the last page it goes back to the first: the one place the pages
// wrap.
static void on_tap(lv_event_t *e)
{
    LV_UNUSED(e);
    lv_point_t p;
    lv_indev_get_point(lv_indev_active(), &p);
    if (p.y < TAP_EDGE || p.y >= BOARD_LCD_V_RES - TAP_EDGE) {
        return;
    }
    s_page = s_page + 1 < s_page_count ? s_page + 1 : 0;
    refresh_pages();
}

// The values go stale without a write when the Mac app quits or the host disconnects.
static void agents_tick(void)
{
    summary_t summary;
    usage_t usage;
    if (summary_get(&summary) != s_summary_known || ble_hid_state() != s_state ||
        ble_hid_host() != s_host) {
        refresh_summary();
    }
    if (usage_get(&usage) != s_usage_known) {
        refresh_pages();
    }
}

const screen_def_t agents_screen = {
    .create = agents_create,
    .knob = agents_knob,
    .tick = agents_tick,
    .page = agents_page,
};
