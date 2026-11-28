#include "countdown.h"

#include <stdio.h>

void countdown_format(char *buf, size_t len, int minutes)
{
    const int hours = minutes / 60;
    const int days = hours / 24;
    if (minutes <= 0) {
        snprintf(buf, len, "now");
    } else if (minutes < 60) {
        snprintf(buf, len, "%dm", minutes);
    } else if (hours < 24) {
        if (minutes % 60) {
            snprintf(buf, len, "%dh %dm", hours, minutes % 60);
        } else {
            snprintf(buf, len, "%dh", hours);
        }
    } else if (hours % 24) {
        snprintf(buf, len, "%dd %dh", days, hours % 24);
    } else {
        snprintf(buf, len, "%dd", days);
    }
}
