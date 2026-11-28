// Device settings in one list, grouped under headers. The row in the middle of the screen has the
// focus: the knob moves it down and up the list, and a drag scrolls the list. A tap acts on the
// row it lands on: a switch flips, a host is picked, and a value row starts editing, so the knob
// changes the value until the next tap. Holding a host row pairs a new Mac in that slot.
#include <stddef.h>
#include <string.h>

#include "battery.h"
#include "ble_hid.h"
#include "config_service.h"
#include "display.h"
#include "esp_lvgl_port.h"
#include "host_slots.h"
#include "screen.h"
#include "settings.h"
#include "theme.h"
#include "usage_sources.h"
#include "widgets.h"

typedef enum {
    FMT_X100,
    FMT_INT,
    FMT_PERCENT,
    FMT_DIRECTION,
    FMT_SLEEP_TIMEOUT,
} item_format_t;

typedef struct {
    const char *name;
    size_t offset;   // field in settings_t; its range comes from settings_range()
    int step;
    item_format_t format;
} item_t;

static const item_t s_display_items[] = {
    { "Brightness",     offsetof(settings_t, brightness),       1,  FMT_PERCENT },
    { "Sleep after",    0,                                      1,  FMT_SLEEP_TIMEOUT },
};

static const item_t s_touchpad_items[] = {
    { "Pointer speed",  offsetof(settings_t, pointer_gain),     25, FMT_X100 },
    { "Acceleration",   offsetof(settings_t, pointer_accel),    5,  FMT_X100 },
    { "Max speed",      offsetof(settings_t, pointer_gain_max), 50, FMT_X100 },
    { "Scroll step",    offsetof(settings_t, scroll_step),      1,  FMT_INT },
    { "Scroll dir",     offsetof(settings_t, scroll_reverse),   1,  FMT_DIRECTION },
};

#define ARRAY_LEN(a)  (sizeof(a) / sizeof((a)[0]))

static const int s_sleep_timeout_values[] = { 0, 15, 30, 60, 120, 300, 600, 900, 1800 };
static const char *const s_usage_names[USAGE_SOURCE_COUNT] = { "Claude", "Codex", "Cursor" };

typedef enum {
    ROW_USAGE,     // switch for a usage source
    ROW_HOST,      // Bluetooth host slot
    ROW_VALUE,     // number or choice changed with the knob
    ROW_BATTERY,   // read-only
} row_kind_t;

typedef enum {
    BATTERY_LEVEL,
    BATTERY_VOLTAGE,
    BATTERY_POWER,
    BATTERY_ROWS,
} battery_row_t;

typedef struct {
    row_kind_t kind;
    int index;             // usage source, host slot or battery row
    const item_t *item;    // ROW_VALUE only
    lv_obj_t *obj;
    lv_obj_t *value;       // label on the right, or the switch of a usage row
    lv_obj_t *bar;         // numeric values only
    lv_obj_t *dot;         // host rows: marks the host DialDeck talks to
} row_t;

#define MAX_ROWS  (USAGE_SOURCE_COUNT + HOST_SLOT_COUNT + ARRAY_LEN(s_display_items) + \
                   ARRAY_LEN(s_touchpad_items) + BATTERY_ROWS)

#define LIST_WIDTH    250
#define LIST_HEIGHT   232
#define LIST_Y        8     // below the screen center, clear of the status bar
#define ROW_HEIGHT    40
#define VALUE_HEIGHT  48    // rows with a bar under the value
#define HEADER_HEIGHT 30

static row_t s_rows[MAX_ROWS];
static int s_row_count;
static int s_focus;
static bool s_editing;
static bool s_scrolling_to_focus;   // our own scroll; its SCROLL_END must not move the focus
static lv_obj_t *s_list;

static int sleep_timeout_index(void)
{
    const int timeout = settings_sleep_timeout();
    for (int i = 0; i < (int)ARRAY_LEN(s_sleep_timeout_values); i++) {
        if (s_sleep_timeout_values[i] == timeout) {
            return i;
        }
    }
    return 2;
}

static int32_t *item_value(const item_t *item)
{
    return (int32_t *)((char *)settings() + item->offset);
}

// LVGL redraws a label on every set, so the 200 ms refresh only touches text that changed.
static void set_text(lv_obj_t *label, const char *text)
{
    if (strcmp(lv_label_get_text(label), text) != 0) {
        lv_label_set_text(label, text);
    }
}

static void render_value(const row_t *row)
{
    const item_t *item = row->item;
    const int v = item->format == FMT_SLEEP_TIMEOUT ? settings_sleep_timeout() : (int)*item_value(item);
    char text[16];
    switch (item->format) {
    case FMT_X100:
        lv_snprintf(text, sizeof(text), "%d.%02d", v / 100, v % 100);
        break;
    case FMT_INT:
        lv_snprintf(text, sizeof(text), "%d", v);
        break;
    case FMT_PERCENT:
        lv_snprintf(text, sizeof(text), "%d%%", v);
        break;
    case FMT_DIRECTION:
        lv_snprintf(text, sizeof(text), "%s", v ? "Reverse" : "Normal");
        break;
    case FMT_SLEEP_TIMEOUT:
        if (v == 0) {
            lv_snprintf(text, sizeof(text), "Never");
        } else if (v < 60) {
            lv_snprintf(text, sizeof(text), "%ds", v);
        } else {
            lv_snprintf(text, sizeof(text), "%dm", v / 60);
        }
        break;
    }
    set_text(row->value, text);
    if (row->bar != NULL) {
        lv_bar_set_value(row->bar, v, LV_ANIM_OFF);
    }
}

static void refresh_values(void)
{
    for (int i = 0; i < s_row_count; i++) {
        if (s_rows[i].kind == ROW_VALUE) {
            render_value(&s_rows[i]);
        }
    }
}

static void refresh_usage_sources(void)
{
    for (int i = 0; i < s_row_count; i++) {
        if (s_rows[i].kind == ROW_USAGE) {
            widget_toggle_set(s_rows[i].value, usage_sources_enabled(s_rows[i].index));
        }
    }
}

static void refresh_hosts(void)
{
    const int active = ble_hid_host();
    const ble_hid_state_t state = ble_hid_state();
    for (int i = 0; i < s_row_count; i++) {
        const row_t *row = &s_rows[i];
        if (row->kind != ROW_HOST) {
            continue;
        }
        const char *text = "Empty";
        if (row->index == active) {
            text = state == BLE_HID_STATE_CONNECTED ? "Connected"
                   : state == BLE_HID_STATE_PAIRING ? "Pairing..."
                   : "Waiting";
        } else if (ble_hid_host_paired(row->index)) {
            text = "Paired";
        }
        set_text(row->value, text);
        lv_obj_set_hidden(row->dot, row->index != active);
    }
}

static void refresh_battery(void)
{
    const bool external = battery_charging();
    const int percent = battery_percent();
    const int mv = battery_voltage_mv();
    char text[BATTERY_ROWS][16];
    if (external || percent < 0) {
        strlcpy(text[BATTERY_LEVEL], "--", sizeof(text[0]));
    } else {
        lv_snprintf(text[BATTERY_LEVEL], sizeof(text[0]), "%d%%", percent);
    }
    if (mv < 0) {
        strlcpy(text[BATTERY_VOLTAGE], "--", sizeof(text[0]));
    } else {
        lv_snprintf(text[BATTERY_VOLTAGE], sizeof(text[0]), "%d.%03dV", mv / 1000, mv % 1000);
    }
    strlcpy(text[BATTERY_POWER], mv < 0 ? "--" : external ? "External" : "Battery", sizeof(text[0]));
    for (int i = 0; i < s_row_count; i++) {
        if (s_rows[i].kind == ROW_BATTERY) {
            set_text(s_rows[i].value, text[s_rows[i].index]);
        }
    }
}

// Focused: a filled row. Editing: the accent, with the value in the accent too.
static void style_rows(void)
{
    for (int i = 0; i < s_row_count; i++) {
        const row_t *row = &s_rows[i];
        const bool focused = i == s_focus;
        const bool editing = focused && s_editing;
        lv_obj_set_style_bg_color(row->obj, editing ? theme_accent() : theme_button_dim(), 0);
        lv_obj_set_style_bg_opa(row->obj, focused ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(row->obj, focused ? 0 : 1, 0);
        if (row->kind != ROW_USAGE) {
            lv_obj_set_style_text_color(row->value, editing ? theme_text() : theme_text_muted(), 0);
        }
    }
}

static void focus(int index)
{
    if (index < 0) {
        index = 0;
    }
    if (index >= s_row_count) {
        index = s_row_count - 1;
    }
    if (index != s_focus) {
        s_editing = false;
    }
    s_focus = index;
    style_rows();
    s_scrolling_to_focus = true;
    lv_obj_scroll_to_view(s_rows[index].obj, LV_ANIM_OFF);
    s_scrolling_to_focus = false;
}

// After a drag, the row the list snapped to the middle takes the focus.
static void on_scroll_end(lv_event_t *e)
{
    LV_UNUSED(e);
    if (s_scrolling_to_focus || s_row_count == 0) {
        return;
    }
    lv_area_t list;
    lv_obj_get_coords(s_list, &list);
    const int middle = (list.y1 + list.y2) / 2;
    int nearest = s_focus;
    int best = LV_COORD_MAX;
    for (int i = 0; i < s_row_count; i++) {
        lv_area_t a;
        lv_obj_get_coords(s_rows[i].obj, &a);
        const int d = LV_ABS((a.y1 + a.y2) / 2 - middle);
        if (d < best) {
            best = d;
            nearest = i;
        }
    }
    if (nearest != s_focus) {
        s_focus = nearest;
        s_editing = false;
        style_rows();
    }
}

static void on_row(lv_event_t *e)
{
    const int index = (int)(intptr_t)lv_event_get_user_data(e);
    const bool again = index == s_focus;
    focus(index);
    const row_t *row = &s_rows[index];
    switch (row->kind) {
    case ROW_USAGE: {
        const bool on = !usage_sources_enabled(row->index);
        usage_sources_set_enabled(row->index, on);
        widget_toggle_set(row->value, on);
        config_service_notify_usage_sources();
        break;
    }
    case ROW_HOST:
        if (row->index != ble_hid_host() || ble_hid_state() != BLE_HID_STATE_CONNECTED) {
            ble_hid_select_host(row->index);
        }
        refresh_hosts();
        break;
    case ROW_VALUE:
        s_editing = !(again && s_editing);
        style_rows();
        break;
    case ROW_BATTERY:
        break;
    }
}

static void on_host_hold(lv_event_t *e)
{
    const int index = (int)(intptr_t)lv_event_get_user_data(e);
    focus(index);
    ble_hid_pair_host(s_rows[index].index);
    refresh_hosts();
}

static void change_value(const row_t *row, int detents)
{
    const item_t *item = row->item;
    if (item->format == FMT_SLEEP_TIMEOUT) {
        const int count = ARRAY_LEN(s_sleep_timeout_values);
        int index = sleep_timeout_index() + detents;
        index = index < 0 ? 0 : (index >= count ? count - 1 : index);
        const int seconds = s_sleep_timeout_values[index];
        if (seconds != settings_sleep_timeout()) {
            settings_set_sleep_timeout(seconds);
            display_set_sleep_timeout(seconds);
            render_value(row);
        }
        return;
    }
    int32_t *value = item_value(item);
    int min, max;
    settings_range(item->offset, &min, &max);
    int v = *value + detents * item->step;
    v = v < min ? min : (v > max ? max : v);
    if (v == *value) {
        return;
    }
    *value = v;
    if (item->offset == offsetof(settings_t, brightness)) {
        display_set_brightness(v);
    }
    render_value(row);
    settings_changed();
}

static void knob(int detents)
{
    if (detents == 0 || s_row_count == 0) {
        return;
    }
    if (s_editing) {
        change_value(&s_rows[s_focus], detents);
    } else {
        focus(s_focus + detents);
    }
}

static void leave(void)
{
    if (s_editing) {
        s_editing = false;
        style_rows();
    }
}

static void header_create(const char *name, const char *hint)
{
    lv_obj_t *header = lv_obj_create(s_list);
    lv_obj_remove_style_all(header);
    lv_obj_set_size(header, LV_PCT(100), HEADER_HEIGHT);
    lv_obj_set_style_pad_hor(header, 10, 0);
    lv_obj_set_clickable(header, false);
    // Only rows take the focus, so the list never snaps a header to the middle.
    lv_obj_set_snappable(header, false);

    lv_obj_t *label = lv_label_create(header);
    lv_label_set_text(label, name);
    lv_obj_set_style_text_color(label, theme_accent_text(), 0);
    lv_obj_align(label, LV_ALIGN_BOTTOM_LEFT, 0, -4);
    if (hint != NULL) {
        lv_obj_t *h = lv_label_create(header);
        lv_label_set_text(h, hint);
        lv_obj_set_style_text_color(h, theme_text_muted(), 0);
        lv_obj_align(h, LV_ALIGN_BOTTOM_RIGHT, 0, -4);
    }
}

static row_t *row_add(row_kind_t kind, int index, const char *name)
{
    const int i = s_row_count++;
    row_t *row = &s_rows[i];
    row->kind = kind;
    row->index = index;
    void *user_data = (void *)(intptr_t)i;
    if (kind == ROW_USAGE) {
        row->obj = widget_toggle_row(s_list, name, &row->value, on_row, user_data);
    } else {
        row->obj = widget_row(s_list, name, &row->value, on_row, LV_EVENT_SHORT_CLICKED, user_data);
    }
    lv_obj_set_height(row->obj, ROW_HEIGHT);
    lv_obj_set_style_radius(row->obj, ROW_HEIGHT / 2, 0);
    lv_obj_set_style_pad_hor(row->obj, 16, 0);
    lv_obj_set_style_border_color(row->obj, theme_button_dim(), 0);
    lv_obj_set_style_border_side(row->obj, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_scroll_dir(row->obj, LV_DIR_NONE);
    return row;
}

static void value_rows_add(const item_t *items, int count)
{
    for (int i = 0; i < count; i++) {
        row_t *row = row_add(ROW_VALUE, 0, items[i].name);
        row->item = &items[i];
        const item_format_t f = items[i].format;
        if (f == FMT_X100 || f == FMT_INT || f == FMT_PERCENT) {
            lv_obj_set_height(row->obj, VALUE_HEIGHT);
            lv_obj_set_style_radius(row->obj, VALUE_HEIGHT / 2, 0);
            lv_obj_align(lv_obj_get_child(row->obj, 0), LV_ALIGN_TOP_LEFT, 0, 7);
            lv_obj_align(row->value, LV_ALIGN_TOP_RIGHT, 0, 7);
            row->bar = lv_bar_create(row->obj);
            lv_obj_set_size(row->bar, LIST_WIDTH - 64, 3);
            lv_obj_align(row->bar, LV_ALIGN_BOTTOM_MID, 0, -9);
            lv_obj_set_style_bg_color(row->bar, theme_button(), LV_PART_MAIN);
            lv_obj_set_style_bg_color(row->bar, theme_accent_text(), LV_PART_INDICATOR);
            lv_obj_set_clickable(row->bar, false);
            int min, max;
            settings_range(items[i].offset, &min, &max);
            lv_bar_set_range(row->bar, min, max);
        }
    }
}

// Runs on the NimBLE host task when the Mac app replaces the settings.
static void on_settings_change(void)
{
    lvgl_port_lock(0);
    refresh_values();
    lvgl_port_unlock();
    display_set_brightness(settings()->brightness);
    display_set_sleep_timeout(settings_sleep_timeout());
}

static void on_usage_sources_change(void)
{
    lvgl_port_lock(0);
    refresh_usage_sources();
    lvgl_port_unlock();
}

static void tick(void)
{
    refresh_hosts();
    refresh_battery();
}

static void create(lv_obj_t *scr)
{
    s_list = widget_list(scr, LIST_Y);
    lv_obj_set_size(s_list, LIST_WIDTH, LIST_HEIGHT);
    lv_obj_set_style_pad_row(s_list, 0, 0);
    // Room above the first row and below the last, so either can come to the middle.
    lv_obj_set_style_pad_ver(s_list, LIST_HEIGHT / 2 - ROW_HEIGHT / 2, 0);
    lv_obj_set_scroll_dir(s_list, LV_DIR_VER);
    lv_obj_set_scroll_snap_y(s_list, LV_SCROLL_SNAP_CENTER);
    lv_obj_set_scroll_elastic(s_list, false);
    lv_obj_set_scrollable(s_list, true);
    lv_obj_set_scrollbar_mode(s_list, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_event_cb(s_list, on_scroll_end, LV_EVENT_SCROLL_END, NULL);

    header_create("Usage", NULL);
    for (int i = 0; i < USAGE_SOURCE_COUNT; i++) {
        row_add(ROW_USAGE, i, s_usage_names[i]);
    }

    header_create("Bluetooth", "Hold: pair");
    for (int i = 0; i < HOST_SLOT_COUNT; i++) {
        char name[24];
        lv_snprintf(name, sizeof(name), "Host %d", i + 1);
        row_t *row = row_add(ROW_HOST, i, name);
        lv_obj_add_event_cb(row->obj, on_host_hold, LV_EVENT_LONG_PRESSED, (void *)(intptr_t)(s_row_count - 1));
        row->dot = lv_obj_create(row->obj);
        lv_obj_remove_style_all(row->dot);
        lv_obj_set_size(row->dot, 6, 6);
        lv_obj_set_style_radius(row->dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_opa(row->dot, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(row->dot, theme_accent_text(), 0);
        lv_obj_set_clickable(row->dot, false);
        lv_obj_align(row->dot, LV_ALIGN_LEFT_MID, -10, 0);
    }

    header_create("Display", "Tap, then turn");
    value_rows_add(s_display_items, ARRAY_LEN(s_display_items));

    header_create("Touchpad", NULL);
    value_rows_add(s_touchpad_items, ARRAY_LEN(s_touchpad_items));

    header_create("Battery", NULL);
    static const char *const battery_names[BATTERY_ROWS] = { "Level", "Voltage", "Power" };
    for (int i = 0; i < BATTERY_ROWS; i++) {
        row_add(ROW_BATTERY, i, battery_names[i]);
    }

    refresh_values();
    refresh_usage_sources();
    refresh_hosts();
    refresh_battery();
    s_focus = -1;
    lv_obj_update_layout(s_list);
    focus(0);

    settings_on_change(on_settings_change);
    usage_sources_on_change(on_usage_sources_change);
}

const screen_def_t settings_screen = {
    .create = create,
    .knob = knob,
    .tick = tick,
    .leave = leave,
    .owns_drag = true,
};
