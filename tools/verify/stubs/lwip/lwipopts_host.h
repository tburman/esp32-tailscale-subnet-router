/* Host-side lwIP configuration for the verification harnesses.
 *
 * Everything here is a *stub assumption*: the firmware builds against
 * ESP-IDF's esp-lwip. The values below are the ones this repository's
 * sdkconfig.defaults relies on (see CONFIG_LWIP_DNS_MAX_SERVERS, the
 * IPv4-only build), and they are restated next to every CBMC result.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#define LWIP_IPV4         1
#define LWIP_IPV6         0
#define LWIP_DNS          1
#define LWIP_DHCP         1
#define DNS_MAX_SERVERS   3        /* CONFIG_LWIP_DNS_MAX_SERVERS default */
#define IP_SOF_BROADCAST  0
#define LWIP_DEBUG        0
#define LWIP_TCPIP_CORE_LOCKING 0
#define MEM_SIZE          (16 * 1024)
#define LWIP_HOOK_FILENAME "lwip_route_hook.h"
