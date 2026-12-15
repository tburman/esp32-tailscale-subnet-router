/* Captive-portal decision logic. See captive_logic.h.
 *
 * SPDX-License-Identifier: MIT
 */
#include "captive_logic.h"

#include <string.h>
#include <strings.h>

/* ───────────────────── Probe classification ───────────────────── */

/* Find a header's value in the header block. Returns its start and sets *vlen,
 * or NULL. A last line without its newline was cut off and does not count. `head` points at the status line, `end` just past the headers. */
static const char *find_header(const char *head, const char *end,
                               const char *name, size_t *vlen)
{
    size_t nlen = strlen(name);
    const char *line = memchr(head, '\n', (size_t)(end - head));
    while (line && ++line < end) {
        const char *eol = memchr(line, '\n', (size_t)(end - line));
        if (!eol) return NULL;
        const char *stop = eol;
        if ((size_t)(stop - line) > nlen && line[nlen] == ':' &&
            strncasecmp(line, name, nlen) == 0) {
            const char *v = line + nlen + 1;
            while (v < stop && (*v == ' ' || *v == '\t')) v++;
            while (stop > v && (stop[-1] == '\r' || stop[-1] == ' ' || stop[-1] == '\t')) stop--;
            *vlen = (size_t)(stop - v);
            return v;
        }
        line = eol;
    }
    return NULL;
}

/* The URL comes from an untrusted network and ends up as a link in the web
 * UI: accept only absolute http(s) with printable ASCII and no quoting or
 * markup characters. Anything else is dropped, not repaired. */
static bool url_is_safe(const char *u, size_t len)
{
    size_t scheme;
    if (len > 7 && strncasecmp(u, "http://", 7) == 0)       scheme = 7;
    else if (len > 8 && strncasecmp(u, "https://", 8) == 0) scheme = 8;
    else return false;
    if (u[scheme] == '/' || u[scheme] == '?' || u[scheme] == '#') return false;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)u[i];
        if (c <= 0x20 || c >= 0x7F || strchr("\"'<>\\`", c)) return false;
    }
    return true;
}

captive_probe_result_t captive_classify(const char *resp, size_t len,
                                        char *url_out, size_t url_size)
{
    if (url_out && url_size) url_out[0] = '\0';

    /* "HTTP/1.x NNN" */
    if (!resp || len < 12 || memcmp(resp, "HTTP/1.", 7) != 0 || resp[8] != ' ')
        return CAPTIVE_PROBE_FAILED;
    int code = 0;
    for (int i = 9; i < 12; i++) {
        if (resp[i] < '0' || resp[i] > '9') return CAPTIVE_PROBE_FAILED;
        code = code * 10 + (resp[i] - '0');
    }

    if (code == 204) return CAPTIVE_PROBE_ONLINE;

    /* Headers end at the first blank line, or at the data we have. */
    const char *end = resp + len;
    for (const char *p = resp; p + 3 < resp + len; p++) {
        if (memcmp(p, "\r\n\r\n", 4) == 0) { end = p + 2; break; }
    }

    size_t vlen = 0;
    const char *v;
    if (code == 200) {
        /* Transparent proxies turn a 204 into an empty 200. Android reads
         * that as online as well. */
        v = find_header(resp, end, "Content-Length", &vlen);
        if (v && vlen == 1 && v[0] == '0') return CAPTIVE_PROBE_ONLINE;
        return CAPTIVE_PROBE_PORTAL;
    }
    if (code == 511) return CAPTIVE_PROBE_PORTAL;   /* RFC 6585 */
    if (code >= 300 && code < 400) {
        v = find_header(resp, end, "Location", &vlen);
        if (v && url_out && vlen < url_size && url_is_safe(v, vlen)) {
            memcpy(url_out, v, vlen);
            url_out[vlen] = '\0';
        }
        return CAPTIVE_PROBE_PORTAL;
    }
    /* Other codes are a broken server or proxy, not a sign-in page. */
    return CAPTIVE_PROBE_FAILED;
}

/* ───────────────────── State and window ───────────────────── */

static void window_start(captive_logic_t *l, int64_t now_ms)
{
    l->window_open    = true;
    l->window_ends_ms = now_ms + CAPTIVE_WINDOW_MS;
}

void captive_logic_init(captive_logic_t *l, bool auto_window)
{
    memset(l, 0, sizeof *l);
    l->state       = CAPTIVE_OFFLINE;
    l->auto_window = auto_window;
    for (int i = 0; i < CAPTIVE_AUTO_MAX; i++) l->auto_started_ms[i] = -CAPTIVE_AUTO_PERIOD_MS;
}

/* The oldest of the last CAPTIVE_AUTO_MAX automatic windows is an hour old. */
static bool hourly_quota_left(const captive_logic_t *l, int64_t now_ms)
{
    int64_t oldest = l->auto_started_ms[l->auto_next];
    return now_ms - oldest >= CAPTIVE_AUTO_PERIOD_MS;
}

static bool auto_window_allowed(const captive_logic_t *l, int64_t now_ms)
{
    if (!l->auto_window || l->auto_window_used || l->auto_declined) return false;
    return !l->window_open && hourly_quota_left(l, now_ms);
}

void captive_logic_uplink(captive_logic_t *l, bool up)
{
    /* A new association can be a different network, so consent given on the
     * previous one ends here. The hourly limit on automatic windows stays. */
    l->window_open      = false;
    l->auto_window_used = false;
    l->auto_declined    = false;
    l->portal_url[0]    = '\0';
    l->state            = up ? CAPTIVE_CHECKING : CAPTIVE_OFFLINE;
}

void captive_logic_probe(captive_logic_t *l, captive_probe_result_t r,
                         const char *url, bool tunnel_up, int64_t now_ms)
{
    if (l->state == CAPTIVE_OFFLINE) return;

    switch (r) {
    case CAPTIVE_PROBE_ONLINE:
        /* Signed in: the bypass has done its job. A window opened by hand
         * while already online stays: some portals let the probe hosts
         * through, and then "online" proves nothing. */
        if (!l->opened_while_online) l->window_open = false;
        l->auto_window_used = false;
        l->portal_url[0]    = '\0';
        l->state            = CAPTIVE_ONLINE;
        break;

    case CAPTIVE_PROBE_PORTAL:
        l->state = CAPTIVE_PORTAL;
        strncpy(l->portal_url, url ? url : "", sizeof l->portal_url - 1);
        l->portal_url[sizeof l->portal_url - 1] = '\0';
        l->opened_while_online = false;   /* the next "online" means signed in */
        /* The tunnel came up after all: the network lets it through, so an
         * automatic bypass has nothing left to do. */
        if (tunnel_up && l->window_open && l->opened_automatically) l->window_open = false;
        if (!tunnel_up && auto_window_allowed(l, now_ms)) {
            l->auto_window_used = true;
            l->auto_started_ms[l->auto_next] = now_ms;
            l->auto_next = (l->auto_next + 1) % CAPTIVE_AUTO_MAX;
            l->opened_automatically = true;
            window_start(l, now_ms);
        }
        break;

    case CAPTIVE_PROBE_FAILED:
        /* Portals drop the odd probe. Keep the verdict while someone may be
         * in the middle of signing in, or the DNS mode would flap. */
        if (l->state == CAPTIVE_PORTAL && l->window_open) break;
        l->portal_url[0] = '\0';
        l->state         = CAPTIVE_NO_INTERNET;
        break;
    }
}

bool captive_logic_open(captive_logic_t *l, int64_t now_ms)
{
    if (l->state == CAPTIVE_OFFLINE) return false;
    l->opened_while_online  = l->state == CAPTIVE_ONLINE;
    l->opened_automatically = false;
    window_start(l, now_ms);
    return true;
}

void captive_logic_close(captive_logic_t *l)
{
    l->window_open   = false;
    l->auto_declined = true;   /* closed on purpose: do not reopen by itself */
}

void captive_logic_tick(captive_logic_t *l, int64_t now_ms)
{
    if (l->window_open && now_ms >= l->window_ends_ms) l->window_open = false;
}

const char *captive_state_name(captive_state_t s)
{
    switch (s) {
    case CAPTIVE_OFFLINE:     return "offline";
    case CAPTIVE_CHECKING:    return "checking";
    case CAPTIVE_ONLINE:      return "online";
    case CAPTIVE_PORTAL:      return "portal";
    case CAPTIVE_NO_INTERNET: return "no_internet";
    }
    return "offline";
}
