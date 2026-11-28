#include "status_bar.h"

#include <stdio.h>
#include <string.h>

#include "battery.h"
#include "ble_hid.h"
#include "agents_screen.h"
#include "summary.h"
#include "theme.h"
#include "ui.h"
#include "widgets.h"

typedef struct {
    lv_obj_t *ble;
    lv_obj_t *battery;
    lv_obj_t *agents;
} status_bar_t;

static status_bar_t s_bars[UI_SCREEN_COUNT];
static int s_count;

void status_bar_create(lv_obj_t *scr)
{
    lv_obj_t *bar = lv_obj_create(scr);
    lv_obj_remove_style_all(bar);
    lv_obj_set_size(bar, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(bar, 14, 0);
    lv_obj_set_style_text_font(bar, THEME_FONT_BODY, 0);
    lv_obj_set_clickable(bar, false);
    lv_obj_align(bar, LV_ALIGN_TOP_MID, 0, THEME_STATUS_Y);

    status_bar_t *s = &s_bars[s_count++];
    s->ble = lv_label_create(bar);
    s->battery = lv_label_create(bar);
    s->agents = lv_label_create(bar);
}

static void battery_text(char *buf, size_t len)
{
    const int percent = battery_percent();
    if (battery_charging()) {
        snprintf(buf, len, LV_SYMBOL_CHARGE);
    } else if (percent < 0) {
        snprintf(buf, len, LV_SYMBOL_BATTERY_EMPTY);
    } else {
        const char *icon = percent > 80 ? LV_SYMBOL_BATTERY_FULL
                           : percent > 55 ? LV_SYMBOL_BATTERY_3
                           : percent > 30 ? LV_SYMBOL_BATTERY_2
                           : percent > 10 ? LV_SYMBOL_BATTERY_1
                           : LV_SYMBOL_BATTERY_EMPTY;
        snprintf(buf, len, "%d%% %s", percent, icon);
    }
}

void status_bar_refresh(void)
{
    const ble_hid_state_t state = ble_hid_state();
    const lv_color_t ble_color = state == BLE_HID_STATE_CONNECTED ? theme_accent_text()
                                 : state == BLE_HID_STATE_PAIRING ? theme_warning()
                                 : state == BLE_HID_STATE_ADVERTISING ? theme_text_muted()
                                 : theme_button_dim();
    char ble[16];
    snprintf(ble, sizeof(ble), LV_SYMBOL_BLUETOOTH "%d", ble_hid_host() + 1);

    char battery[16];
    battery_text(battery, sizeof(battery));
    const lv_color_t battery_color = battery_low() ? theme_danger() : theme_text_muted();

    // Agents needing the user, else agents working, with their count. With neither, a dim dot;
    // dimmer still before the Mac app has sent anything.
    summary_t summary;
    const bool known = summary_get(&summary);
    const int needs_you = summary_total(&summary, SUMMARY_NEEDS_YOU);
    const int working = summary_total(&summary, SUMMARY_WORKING);
    char agents[16];
    lv_color_t agents_color;
    if (needs_you > 0 || working > 0) {
        const summary_state_t state = needs_you > 0 ? SUMMARY_NEEDS_YOU : SUMMARY_WORKING;
        snprintf(agents, sizeof(agents), "%s%d", agents_state_icon(state), needs_you > 0 ? needs_you : working);
        agents_color = agents_state_color(state);
    } else {
        snprintf(agents, sizeof(agents), "%s", agents_state_icon(SUMMARY_IDLE));
        agents_color = known ? theme_text_muted() : theme_button_dim();
    }

    // Refreshed every 200 ms: leave the bars alone unless something changed, so an idle screen
    // is not redrawn.
    static char last[3][16];
    static lv_color_t last_ble_color;
    static lv_color_t last_battery_color;
    static lv_color_t last_agents_color;
    static bool drawn;
    if (drawn && strcmp(last[0], ble) == 0 && strcmp(last[1], battery) == 0 && strcmp(last[2], agents) == 0 &&
        lv_color_eq(last_ble_color, ble_color) && lv_color_eq(last_battery_color, battery_color) &&
        lv_color_eq(last_agents_color, agents_color)) {
        return;
    }
    drawn = true;
    strlcpy(last[0], ble, sizeof(last[0]));
    strlcpy(last[1], battery, sizeof(last[1]));
    strlcpy(last[2], agents, sizeof(last[2]));
    last_ble_color = ble_color;
    last_battery_color = battery_color;
    last_agents_color = agents_color;

    for (int i = 0; i < s_count; i++) {
        widget_label_set_text(s_bars[i].ble, ble);
        lv_obj_set_style_text_color(s_bars[i].ble, ble_color, 0);
        widget_label_set_text(s_bars[i].battery, battery);
        lv_obj_set_style_text_color(s_bars[i].battery, battery_color, 0);
        widget_label_set_text(s_bars[i].agents, agents);
        lv_obj_set_style_text_color(s_bars[i].agents, agents_color, 0);
    }
}
