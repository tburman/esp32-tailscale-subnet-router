/* On-board WS2812 status LED over RMT TX.
 *
 * The encoder is the IDF led_strip example's recipe split in two: a bytes
 * encoder for the 24-bit GRB payload, then a copy encoder for the 50 us
 * reset latch. Updates happen only on a pattern change or a blink edge, so
 * the two transmits per update are cheap.
 *
 * SPDX-License-Identifier: MIT
 */
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "driver/rmt_tx.h"
#include "esp_log.h"
#include "nvs_params.h"

#include "status_led.h"
#include "status_led_logic.h"

/* ap_connect lives in main.c: 1 once the STA has an IP, 0 on disconnect. */
extern volatile int ap_connect;

/* tailscale_manager.c: polls microlink and refreshes its cached tunnel
 * IP, so it is sampled about once a second rather than on every tick. */
extern bool tailscale_is_connected(void);

static const char *TAG = "status_led";

/* 10 MHz resolution: 1 tick = 0.1 us, comfortable for WS2812 timing. */
#define LED_RMT_RESOLUTION_HZ 10000000
#define LED_TICK_MS          250
#define LED_TUNNEL_CHECK_MS  1000
/* Blink at 1 Hz with 50 % duty: two 250 ms ticks lit, two dark. */
#define LED_BLINK_TICKS      2
/* 10 % brightness. Full 255 is blinding on the devkit LED. */
#define LED_LEVEL            25

/* Last applied pattern, read by the httpd task for /api/status. A word
 * write is atomic on xtensa, so a plain volatile is enough. */
static volatile status_led_pattern_t s_pattern = STATUS_LED_OFF;
/* Pin the task drives, -1 until RMT is up. Same atomic-word argument. */
static volatile int s_active_gpio = -1;

int status_led_active_gpio(void)
{
    return s_active_gpio;
}

int status_led_gpio(void)
{
    int32_t saved;
    if (nvs_param_get_int(STATUS_LED_NVS_KEY, &saved) == ESP_OK) return (int)saved;
    return CONFIG_STATUS_LED_GPIO;
}

bool status_led_gpio_valid(int gpio)
{
    if (gpio == -1) return true;
    if (gpio < 0 || gpio > 48) return false;
    /* 26..37 are the SPI flash and octal PSRAM pins. */
    if (gpio >= 26 && gpio <= 37) return false;
    return true;
}

const char *status_led_state_name(void)
{
    return status_led_pattern_name(s_pattern);
}

/* GRB payload for one pixel at LED_LEVEL. Order is G, R, B. */
static void led_fill(uint8_t *grb, status_led_pattern_t pattern, bool lit)
{
    memset(grb, 0, 3);
    if (!lit) return;
    switch (pattern) {
    case STATUS_LED_RED:
    case STATUS_LED_BLINK_RED:
        grb[1] = LED_LEVEL;
        break;
    case STATUS_LED_GREEN:
        grb[0] = LED_LEVEL;
        break;
    default:
        break;
    }
}

/* One pixel in GRB at LED_LEVEL, then the reset latch that makes the
 * WS2812 keep it. Best effort: a transmit error just leaves the old
 * colour on the LED until the next update. */
static void led_send(rmt_channel_handle_t chan, rmt_encoder_handle_t bytes_enc,
                     rmt_encoder_handle_t copy_enc, const rmt_symbol_word_t *reset_code,
                     const uint8_t grb[3])
{
    rmt_transmit_config_t tx_cfg = { .loop_count = 0 };
    if (rmt_transmit(chan, bytes_enc, grb, 3, &tx_cfg) != ESP_OK) return;
    if (rmt_tx_wait_all_done(chan, pdMS_TO_TICKS(100)) != ESP_OK) return;
    if (rmt_transmit(chan, copy_enc, reset_code, sizeof *reset_code, &tx_cfg) != ESP_OK) return;
    rmt_tx_wait_all_done(chan, pdMS_TO_TICKS(100));
}

static void status_led_task(void *arg)
{
    /* The pin comes from status_led_init(): this task's stack is in PSRAM,
     * and reading NVS here would trip the flash driver's stack assert. */
    int gpio = (int)(intptr_t)arg;

    rmt_channel_handle_t chan = NULL;
    rmt_encoder_handle_t bytes_enc = NULL;
    rmt_encoder_handle_t copy_enc  = NULL;
    rmt_tx_channel_config_t chan_cfg = {
        .clk_src           = RMT_CLK_SRC_DEFAULT,
        .gpio_num          = gpio,
        .mem_block_symbols = 48,
        .resolution_hz     = LED_RMT_RESOLUTION_HZ,
        .trans_queue_depth = 1,
    };
    rmt_bytes_encoder_config_t bytes_cfg = {
        .bit0 = {
            .level0    = 1,
            .duration0 = 3,     /* T0H 0.3 us */
            .level1    = 0,
            .duration1 = 9,     /* T0L 0.9 us */
        },
        .bit1 = {
            .level0    = 1,
            .duration0 = 9,     /* T1H 0.9 us */
            .level1    = 0,
            .duration1 = 3,     /* T1L 0.3 us */
        },
        .flags.msb_first = 1,
    };
    /* Empty struct: the copy encoder takes no settings beyond the
     * pointer being non-NULL. */
    rmt_copy_encoder_config_t copy_cfg = {};

    esp_err_t err = rmt_new_tx_channel(&chan_cfg, &chan);
    if (err == ESP_OK) err = rmt_new_bytes_encoder(&bytes_cfg, &bytes_enc);
    if (err == ESP_OK) err = rmt_new_copy_encoder(&copy_cfg, &copy_enc);
    if (err == ESP_OK) err = rmt_enable(chan);
    if (err != ESP_OK) {
        /* Bad pin or RMT out of memory: say so once and go away. The
         * router keeps running without an LED. */
        ESP_LOGE(TAG, "RMT init on GPIO %d failed: %s - LED off", gpio, esp_err_to_name(err));
        if (bytes_enc) rmt_del_encoder(bytes_enc);
        if (copy_enc)  rmt_del_encoder(copy_enc);
        if (chan)      rmt_del_channel(chan);
        vTaskDeleteWithCaps(NULL);
        return;
    }

    /* 50 us reset latch, as two 25 us low halves. */
    rmt_symbol_word_t reset_code = {
        .level0    = 0,
        .duration0 = LED_RMT_RESOLUTION_HZ / 1000000 * 25,
        .level1    = 0,
        .duration1 = LED_RMT_RESOLUTION_HZ / 1000000 * 25,
    };
    s_active_gpio = gpio;
    ESP_LOGI(TAG, "status LED on GPIO %d", gpio);

    TickType_t last_wake = xTaskGetTickCount();
    TickType_t tunnel_checked = last_wake;
    int blink_count = 0;
    bool lit_applied = false;
    /* Sentinel outside the enum so the first tick always draws. */
    status_led_pattern_t applied = (status_led_pattern_t)-1;
    bool tunnel_up = false;
    uint8_t grb[3];

    while (1) {
        TickType_t now = xTaskGetTickCount();
        if ((now - tunnel_checked) * portTICK_PERIOD_MS >= LED_TUNNEL_CHECK_MS) {
            tunnel_checked = now;
            tunnel_up = tailscale_is_connected();
        }

        status_led_pattern_t pattern = status_led_pattern(ap_connect != 0, tunnel_up);
        s_pattern = pattern;

        /* Blink: lit for the first half of each 1 Hz cycle. */
        bool lit = true;
        if (pattern == STATUS_LED_BLINK_RED) {
            lit = (blink_count % (LED_BLINK_TICKS * 2)) < LED_BLINK_TICKS;
            blink_count++;
        }

        if (pattern != applied || lit != lit_applied) {
            led_fill(grb, pattern, lit);
            led_send(chan, bytes_enc, copy_enc, &reset_code, grb);
            applied = pattern;
            lit_applied = lit;
        }

        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(LED_TICK_MS));
    }
}

void status_led_init(void)
{
    /* Read the pin here, on the caller's internal-RAM stack: NVS reads
     * flash, and the flash driver asserts when the calling task's stack
     * is in PSRAM. */
    int gpio = status_led_gpio();
    if (!status_led_gpio_valid(gpio)) {
        ESP_LOGE(TAG, "invalid GPIO %d for the status LED - staying off", gpio);
        return;
    }
    if (gpio < 0) {
        ESP_LOGI(TAG, "status LED disabled (-1)");
        return;
    }
    /* The stack lives in PSRAM, so its size costs no internal RAM. The task
     * used ~1.5 KB (high-water mark 1056 B free of 2560 B), so keep 2560 B.
     * The task never touches flash, so it is safe with a PSRAM stack. */
    if (xTaskCreateWithCaps(status_led_task, "status_led", 2560, (void *)(intptr_t)gpio, 1,
                            NULL, MALLOC_CAP_SPIRAM) != pdPASS) {
        ESP_LOGE(TAG, "task create failed - no status LED");
    }
}
