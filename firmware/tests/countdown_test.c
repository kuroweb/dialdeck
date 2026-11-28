// Host test for countdown_format. From firmware/:
//   cc -Wall -Werror -I main -o /tmp/countdown_test tests/countdown_test.c main/countdown.c && /tmp/countdown_test
#include <stdio.h>
#include <string.h>

#include "countdown.h"

static int s_failures;

static void expect(int minutes, const char *want)
{
    char got[16];
    countdown_format(got, sizeof(got), minutes);
    if (strcmp(got, want) != 0) {
        printf("countdown_format(%d) = \"%s\", want \"%s\"\n", minutes, got, want);
        s_failures++;
    }
}

int main(void)
{
    expect(-5, "now");
    expect(0, "now");
    expect(1, "1m");
    expect(59, "59m");
    expect(60, "1h");
    expect(61, "1h 1m");
    expect(5 * 60 + 12, "5h 12m");
    expect(24 * 60 - 1, "23h 59m");
    expect(24 * 60, "1d");
    expect(24 * 60 + 59, "1d");
    expect(3 * 24 * 60 + 4 * 60 + 30, "3d 4h");
    expect(7 * 24 * 60, "7d");
    expect(0xFFFE, "45d 12h");
    if (s_failures == 0) {
        printf("countdown_test: ok\n");
    }
    return s_failures != 0;
}
