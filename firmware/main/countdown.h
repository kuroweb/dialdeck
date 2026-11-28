#pragma once

#include <stddef.h>

// Time left until a usage window resets, in Orca's form: "12m", "5h 12m", "5h", "3d 4h", "3d".
// Whole units, rounded down. 0 is "now": the Mac app sends whole minutes and 0 once the reset
// has passed. Pure C, so it builds on the host for firmware/tests.
void countdown_format(char *buf, size_t len, int minutes);
