/* Host test for main/status_led_logic.c. Run: tools/host_tests/run.sh
 *
 * SPDX-License-Identifier: MIT
 */
#include <stdio.h>
#include <string.h>

#include "status_led_logic.h"

static int s_failed;
#define CHECK(cond) do { if (!(cond)) { s_failed++; \
    printf("FAIL %s:%d  %s\n", __func__, __LINE__, #cond); } } while (0)

static void test_pattern(void)
{
    CHECK(status_led_pattern(false, false) == STATUS_LED_BLINK_RED);
    CHECK(status_led_pattern(false, true)  == STATUS_LED_BLINK_RED);
    CHECK(status_led_pattern(true,  false) == STATUS_LED_RED);
    CHECK(status_led_pattern(true,  true)  == STATUS_LED_GREEN);
}

static void test_names(void)
{
    CHECK(strcmp(status_led_pattern_name(STATUS_LED_OFF),        "off") == 0);
    CHECK(strcmp(status_led_pattern_name(STATUS_LED_BLINK_RED),  "blink_red") == 0);
    CHECK(strcmp(status_led_pattern_name(STATUS_LED_RED),        "red") == 0);
    CHECK(strcmp(status_led_pattern_name(STATUS_LED_GREEN),      "green") == 0);
    /* Unrecognised values still serialise to something safe. */
    CHECK(strcmp(status_led_pattern_name((status_led_pattern_t)99), "off") == 0);
}

int main(void)
{
    test_pattern();
    test_names();
    if (s_failed) {
        printf("status_led_logic: %d failure(s)\n", s_failed);
        return 1;
    }
    printf("status_led_logic: OK\n");
    return 0;
}
