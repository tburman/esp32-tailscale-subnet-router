/* Minimal tcpip_callback API for the host build: callbacks run inline. */
#ifndef STUB_LWIP_TCPIP_H
#define STUB_LWIP_TCPIP_H

#include "lwip/err.h"

typedef void (*tcpip_callback_fn)(void *ctx);

struct tcpip_callback_msg {
    tcpip_callback_fn fn;
    void             *ctx;
};

err_t tcpip_callback_wait(tcpip_callback_fn fn, void *ctx);
struct tcpip_callback_msg *tcpip_callbackmsg_new(tcpip_callback_fn fn, void *ctx);
void tcpip_callbackmsg_delete(struct tcpip_callback_msg *msg);
err_t tcpip_callbackmsg_trycallback(struct tcpip_callback_msg *msg);

#endif

/* Direct core locking (older revisions call these; the host build has a
 * single thread, so they are no-ops). */
#ifndef LOCK_TCPIP_CORE
#define LOCK_TCPIP_CORE()   do { } while (0)
#define UNLOCK_TCPIP_CORE() do { } while (0)
#endif
