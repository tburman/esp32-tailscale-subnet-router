/* Host implementations of the stubbed platform APIs (see stubs/).
 *
 * Used by the ASan/UBSan reproducers and the exhaustive drivers. The
 * CBMC harnesses provide decidable versions of the same functions
 * instead (see route_hook/cbmc_stubs.c), so a proof never depends on a
 * function body from here.
 *
 * SPDX-License-Identifier: MIT
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_err.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "lwip/netif.h"
#include "lwip/dhcp.h"
#include "lwip/dns.h"
#include "lwip/tcpip.h"
#include "lwip/ip4.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "freertos/idf_additions.h"

/* ---- globals lwIP keeps internally on the target ---- */
struct netif *netif_list = NULL;
struct netif *netif_default = NULL;

static const ip_addr_t *s_dns_servers[DNS_MAX_SERVERS];

void netif_set_default(struct netif *netif) { netif_default = netif; }

const ip_addr_t *dns_getserver(u8_t numdns)
{
    if (numdns >= DNS_MAX_SERVERS) return NULL;
    return s_dns_servers[numdns];
}

void verify_dns_setserver(u8_t numdns, const ip_addr_t *server)
{
    if (numdns < DNS_MAX_SERVERS) s_dns_servers[numdns] = server;
}

/* ---- esp_err / logging ---- */
const char *esp_err_to_name(esp_err_t code)
{
    switch (code) {
    case ESP_OK: return "ESP_OK";
    case ESP_FAIL: return "ESP_FAIL";
    case ESP_ERR_NO_MEM: return "ESP_ERR_NO_MEM";
    case ESP_ERR_INVALID_ARG: return "ESP_ERR_INVALID_ARG";
    case ESP_ERR_INVALID_STATE: return "ESP_ERR_INVALID_STATE";
    default: return "ESP_ERR_UNKNOWN";
    }
}

/* ---- esp_timer ---- */
int64_t esp_timer_get_time(void)
{
    /* Monotonic microseconds; callers only compare and add to. */
    static int64_t fake_us = 0;
    fake_us += 1;
    return fake_us;
}

uint32_t esp_log_timestamp(void)
{
    static uint32_t ms = 0;
    ms += 100;
    return ms;
}

/* ---- heap_caps ---- */
void *heap_caps_malloc(size_t size, uint32_t caps) { (void)caps; return malloc(size); }
void *heap_caps_calloc(size_t n, size_t size, uint32_t caps) { (void)caps; return calloc(n, size); }
void *heap_caps_realloc(void *ptr, size_t size, uint32_t caps) { (void)caps; return realloc(ptr, size); }
void  heap_caps_free(void *ptr) { free(ptr); }
size_t heap_caps_get_free_size(uint32_t caps) { (void)caps; return 1024 * 1024; }

/* ---- FreeRTOS ---- */
void vTaskDelay(TickType_t ticks) { (void)ticks; }
TickType_t xTaskGetTickCount(void) { static TickType_t t = 0; return t++; }

struct verify_sem { int count; };

SemaphoreHandle_t xSemaphoreCreateMutex(void) { return calloc(1, sizeof(struct verify_sem)); }
SemaphoreHandle_t xSemaphoreCreateBinary(void) { return calloc(1, sizeof(struct verify_sem)); }
BaseType_t xSemaphoreTake(SemaphoreHandle_t s, TickType_t ticks) { (void)ticks; if (!s) return pdFALSE; if (s->count > 0) s->count--; return pdTRUE; }
BaseType_t xSemaphoreGive(SemaphoreHandle_t s) { if (!s) return pdFALSE; s->count++; return pdTRUE; }
void vSemaphoreDelete(SemaphoreHandle_t s) { free(s); }

struct verify_task { int unused; };

BaseType_t xTaskCreate(TaskFunction_t fn, const char *name, uint32_t stack_depth,
                       void *arg, UBaseType_t prio, TaskHandle_t *handle)
{
    (void)fn; (void)name; (void)stack_depth; (void)arg; (void)prio;
    if (handle) *handle = calloc(1, sizeof(struct verify_task));
    return pdPASS;
}
void vTaskDelete(TaskHandle_t t) { free(t); }
BaseType_t xTaskCreateWithCaps(TaskFunction_t fn, const char *name, uint32_t stack_depth,
                              void *arg, UBaseType_t prio, TaskHandle_t *handle, UBaseType_t caps)
{
    (void)caps;
    return xTaskCreate(fn, name, stack_depth, arg, prio, handle);
}
void vTaskDeleteWithCaps(TaskHandle_t t) { free(t); }

/* ---- tcpip ---- */
err_t tcpip_callback_wait(tcpip_callback_fn fn, void *ctx)
{
    /* On the target the callback runs in the TCP/IP thread; here it just
     * runs synchronously, which is what the caller expects of "wait". */
    if (fn) fn(ctx);
    return ERR_OK;
}

/* ---- the lwIP functions the hooks wrap ---- */
err_t __real_ip4_route_src_hook(const ip4_addr_t *src, const ip4_addr_t *dest);
err_t __real_ip_napt_forward(struct pbuf *p, struct ip_hdr *iphdr,
                            struct netif *inp, struct netif *outp);
err_t ip4_input(struct pbuf *p, struct netif *inp) { (void)p; (void)inp; return ERR_OK; }

static err_t s_real_route_result = ERR_OK;
struct netif *s_real_route_netif = NULL;

struct netif *__real_ip4_route_src_hook(const ip4_addr_t *src, const ip4_addr_t *dest)
{
    (void)src; (void)dest;
    return s_real_route_netif;
}
void verify_set_real_route(struct netif *n) { s_real_route_netif = n; }

err_t __real_ip_napt_forward(struct pbuf *p, struct ip_hdr *iphdr,
                            struct netif *inp, struct netif *outp)
{
    (void)p; (void)iphdr; (void)inp; (void)outp;
    return s_real_route_result;
}
void verify_set_real_napt_result(err_t e) { s_real_route_result = e; }
