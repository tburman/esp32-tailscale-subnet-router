/* Logging stubs: the messages are format-checked by the compiler but only
 * printed when ROUTE_STUB_LOG=1, so a host test stays quiet. */
#ifndef STUB_ESP_LOG_H
#define STUB_ESP_LOG_H

#include <stdint.h>

uint32_t esp_log_timestamp(void);
void route_stub_log(const char *tag, const char *fmt, ...);

#define ESP_LOGE(tag, fmt, ...) route_stub_log(tag, fmt, ##__VA_ARGS__)
#define ESP_LOGW(tag, fmt, ...) route_stub_log(tag, fmt, ##__VA_ARGS__)
#define ESP_LOGI(tag, fmt, ...) route_stub_log(tag, fmt, ##__VA_ARGS__)
#define ESP_LOGD(tag, fmt, ...) route_stub_log(tag, fmt, ##__VA_ARGS__)

#endif
