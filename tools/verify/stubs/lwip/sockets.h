/* Host stub of lwIP's sockets.h for the verification harnesses: the
 * host's own BSD sockets, with lwIP's sockaddr_in spelled the same.
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include "lwip/opt.h"
#include "lwip/ip_addr.h"

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <errno.h>

typedef struct sockaddr     sockaddr_t;
typedef socklen_t           lwip_socklen_t;
