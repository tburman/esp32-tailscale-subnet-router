/* Minimal microlink surface for the host build: only what the route hook
 * reads. The test controls the answers through route_env.h. */
#ifndef STUB_MICROLINK_H
#define STUB_MICROLINK_H

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#define CONFIG_ML_MAX_PEERS 16

struct netif;
struct microlink_s;
typedef struct microlink_s microlink_t;

typedef struct {
    uint32_t network;
    uint8_t  prefix_len;
} microlink_subnet_route_t;

typedef struct {
    uint32_t                 vpn_ip;      /* host byte order */
    const char              *hostname;
    int                      subnet_route_count;
    microlink_subnet_route_t subnet_routes[8];
} microlink_peer_info_t;

bool microlink_wg_has_peer_ip(struct netif *wg, uint32_t ip_nbo);
int  microlink_get_peer_count(microlink_t *ml);
esp_err_t microlink_get_peer_info(microlink_t *ml, int i, microlink_peer_info_t *out);
esp_err_t microlink_pin_wg_output_netif(microlink_t *ml, struct netif *out);

#endif
