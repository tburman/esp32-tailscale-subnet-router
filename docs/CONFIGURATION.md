# Configuration reference

Every setting below is configured from the device web UI. Changes are
written to NVS; some require a reboot to take effect (the UI flags a
pending reboot when so).

> IP addresses, SSIDs and peer names shown in screenshots throughout the
> docs are generic placeholders.

## Network → Device-wide network

| Field | Meaning |
|---|---|
| **Hostname** | Name sent to the uplink network's DHCP server. The device does not answer mDNS (`.local`) queries. |
| **DNS mapping TTL override** | `0` = off. Overrides the TTL the device applies to DNS-learned routes, for roaming continuity. |

## Network → Uplink networks (STA)

Up to **5** networks, tried in order. Per network:

| Field | Meaning |
|---|---|
| **SSID** | Upstream 2.4 GHz network to join. |
| **Password** | WPA2/WPA3 PSK. Leave empty to keep the stored one. |
| **Static IP** *(optional)* | `ip` / `mask` / `gw` / `dns`; empty = DHCP. |
| **WPA2-Enterprise (EAP)** *(optional)* | Method, phase-2, identity/username/password, optional CA bundle. |

## Network → Access Point (AP)

| Field | Default | Meaning |
|---|---|---|
| **AP SSID** | — | Network this device broadcasts. |
| **AP password** | — | WPA2 PSK; leave empty to keep current. |
| **Channel** | *auto* | Read-only. The single 2.4 GHz radio is shared with the STA, so the AP automatically follows the uplink channel in place (no reboot) — it is not operator-settable. The status page shows the channel the radio is actually on. |
| **AP IP / Subnet mask** | `192.168.4.1` / `255.255.255.0` | The AP subnet. Changing it offers to update the advertised Tailscale route. |
| **DNS served to AP clients** | this device | Empty = the on-board forwarder; or push a specific resolver. |
| **On-board DNS forwarder** | on | Resolver + PSRAM response cache for AP clients. |
| **Forwarder upstream** | learned / `1.1.1.1` | Upstream resolver the forwarder queries. |
| **Hide SSID** | off | Stop broadcasting the SSID in beacons. |

## Network → Wi-Fi sign-in (hotels, airports)

Networks with a sign-in page (a *captive portal*) block everything until somebody signs in on a web page. The router checks for one whenever the uplink connects and regularly after that.

On arrival:

1. Connect a phone or laptop to the router, open its web page, and add the local Wi-Fi under **Network → Uplink networks**. Leave the password empty if the network has none. Save and reboot.
2. Reconnect. Either the device shows its own sign-in prompt, or the **Status** page shows *This Wi-Fi needs a sign-in* with a **Sign in** button.
3. Sign in. Sign-in time ends and the tunnel reconnects within a few seconds. The portal sees one device, the router, so a single sign-in covers every client.

| Field | Default | Meaning |
|---|---|---|
| **Allow sign-in automatically** | on | Start sign-in time when a sign-in page is found, once per occurrence, at most 3 times an hour, and never while the tunnel is connected. Stopping it by hand keeps it from starting again until the uplink changes. Off = only from the button. |
| **Check address** | built-in | Plain `http://` URL that answers 204. Built in: `connectivitycheck.gstatic.com`, then `cp.cloudflare.com`. |

**What sign-in time does.** An exit node fails closed, and the tunnel cannot come up before the sign-in, so the page would be unreachable. **Allow sign-in for 10 min** (on the Network page; the Status page's **Sign in** button does the same and opens the page) starts a period of up to 10 minutes. It is not a window on screen: your device shows the sign-in page itself, or any plain `http://` page redirects to it. During that period client traffic leaves directly through the uplink, **outside the tunnel**, and the local network can see it like that of any other guest. It ends when a check gets through, after 10 minutes, or when the uplink changes. Started while the internet already worked, it runs the full 10 minutes unless stopped: some portals let the check addresses through, so a check getting through proves nothing then. Tailnet peers and the subnet routes they advertise stay in the tunnel throughout; before the tunnel is up they are dropped, not sent to the hotel. On a router that has never reached the tailnet, every 100.64.0.0/10 address counts as a peer, so a sign-in page on such an address loads only if it is on the uplink's own subnet.

Outside sign-in time, traffic that needs the tunnel is dropped while the tunnel is down (booting at a hotel, reconnecting): with an exit node that is all internet traffic, otherwise traffic for tailnet peers and accepted subnet routes. Accepted subnet routes are only known once the router has been connected to the tailnet since it last booted; until then that traffic is treated like any other. With the automatic option on, a network that pretends to have a sign-in page can start sign-in time too; turn it off if that matters more to you than the convenience.

**DNS.** While a sign-in is pending the forwarder uses the uplink's own resolver instead of **Forwarder upstream**, and caches nothing. If **DNS served to AP clients** pins an external resolver, clients bypass the forwarder and some portals will not redirect them.

**If no page appears:** some portals let the check addresses through, so the router believes it is online. Tap **Allow sign-in for 10 min** and visit `http://neverssl.com`.

API: `GET /api/captive`, and `POST /api/captive` with any of `action` (`open`, `close`, `recheck`), `auto_window`, `probe_url`.

## Network → DHCP, clients, denylist, port forwarding

- **DHCP reservations** — pin an IP to a MAC (max 16).
- **Connected clients / Active leases** — live tables with per-client signal.
- **Denied MAC addresses** — block specific clients from associating.
- **Port forwarding** — map an external port to an AP-side client.

## Tailscale

| Field | Meaning |
|---|---|
| **Enabled** | Master switch for the tailnet client. |
| **Auth key** | Tailscale auth key (`tskey-…`). Leave empty to keep current. |
| **Hostname** | Node name on the tailnet. |
| **Login server** | Custom control plane (Headscale). Empty = hosted Tailscale. Accepts `host`, `host:port`, `http://host[:port]`, `https://host[:port]` (TLS validates against public CAs only — no self-signed). Requires Headscale ≥ 0.26 (validated on v0.28.0). |
| **Client version** | `Hostinfo.IPNVersion` reported to the control plane. Empty (default) = not reported. The Tailscale admin console gates some operations (e.g. reassigning a node address) on this and shows "Device is too old" when empty; set e.g. `1.98.9` to clear it, the `version.Long()` hash suffix is added automatically. Headscale users need none of this. Applies on the next restart. |
| **Advertise the AP subnet** | On by default. The AP subnet is announced as a subnet route, computed from the AP settings (so changing the AP address needs no route edit). Peers use it only after you approve it in the admin console. Off = announce only the list below. |
| **Additional advertised subnet routes** | One CIDR per line, on top of the AP subnet — e.g. the uplink LAN (see Source-NAT). |
| **Source-NAT advertised routes** | Off by default. Masquerades traffic forwarded from the tunnel out to the uplink LAN (or out to the internet when this device is an exit node) to the device's own STA IP — the Tailscale default for subnet routers. **On** = the uplink subnet works the moment you advertise it (upstream hosts reply to this device, which un-NATs back into the tunnel). **Off** = the upstream router needs a static route for the tailnet (`100.64.0.0/10 → this device`) instead. Enabling it offers to add your uplink subnet to the advertised routes. ⚠️ Do **not** advertise *and* accept the same subnet — that loops the inbound route back into the tunnel. |
| **Exit node** | Route AP-client public traffic through this tailnet exit node. Fails closed if unreachable. |
| **Max peers** | Upper bound on tracked peers. |
| **Accept peer subnet routes** | Install routes other nodes advertise. |
| **LAN bypass when using an exit node** | RFC1918 destinations stay on the local LAN even with an exit node selected. |

### Offering the router as an exit node

Switch on **Offer this router as an exit node**, save and restart, then
approve the exit node for the device in the Tailscale admin console and
select it on a client. That one switch does three things:

- advertises the default routes (`0.0.0.0/0` and `::/0`) next to the
  subnet routes;
- masquerades the clients' traffic behind the router's uplink address, so
  replies find their way back;
- advertises and runs the DNS service official Tailscale clients expect
  from an exit node. Without it a client reaches addresses but cannot
  resolve names.

What to expect:

- **IPv4 only.** `::/0` is announced because Tailscale wants the pair; IPv6
  traffic from a client is not carried.
- **Roughly 5–6 Mbit/s, and it depends on the setup.** On the reference
  bench an official Linux client gets about 5 Mbit/s on one connection and
  about 6 on four over a direct path (5 MB in 8 s); a contributor measured
  6.3 Mbit/s with a phone on 5G. Less when the path is relayed or when the
  WiFi link to the uplink is poor. Fine for browsing and API calls; do not
  plan video around it.
- **Leave the console log level at WARN** (System → SD card logging) unless
  you are reading the log. Console output is written synchronously on the
  115200-baud UART, so an INFO console costs the tasks that log their
  share of the wire time; before 0.1.32 that alone capped the tunnel at
  about 0.9 Mbit/s. The SD recorder's own level is not affected.
- It **cannot be combined with using an exit node** (the setting below):
  the peers' traffic would go straight back into the tunnel. The save is
  refused if both are set.
- With a selected exit node the same combination is ignored at boot, the
  exit node in use wins.
- A `0.0.0.0/0` typed into the additional routes (how it was done before
  the switch existed) counts as the switch being on, so an upgraded router
  that already offered an exit node also gets the DNS service and the NAT.

The DNS service is a small HTTP server on its own port (41180; clients
learn it from the node's Hostinfo). It runs only in this mode and answers
only requests that arrive on the router's tailnet address from a known
tailnet peer; anything from the AP or the uplink side gets `403`. Lookups
are forwarded to the uplink resolver, over UDP, with TCP for truncated
answers. `POST /dns-query` takes `application/dns-message`,
`GET /dns-query?dns=` takes unpadded base64url; messages up to 4096 bytes.
It does not interpret tailnet ACLs beyond that: a peer the control plane
lets talk to the router may use it.

### Tunnel MTU

`Auto` is recommended — 1280, the Tailscale tunnel MTU. Every peer's tun
device is 1280 whether the path is direct or DERP-relayed, so that is the
largest packet the far end carries; the AP-side TCP MSS clamp (1240) and the
ICMP path-MTU replies follow from it. A fixed MTU can be forced (576–1500)
if a path misbehaves.

## Firewall

Four chains, **first match wins**; an empty chain allows by default.

| Chain | Direction |
|---|---|
| `TO_ESP` | Internet → ESP |
| `FROM_ESP` | ESP → Internet |
| `TO_AP` | Clients → ESP |
| `FROM_AP` | ESP → Clients |

Per rule: **source** / **destination** (`any` or CIDR), **protocol**
(Any / ICMP / TCP / UDP), **source/dest port** (`0` = any, TCP/UDP only),
**action** (Allow / Deny).

## SNMP

Read-only SNMPv1/v2c agent, **off by default**. When enabled it binds
UDP `0.0.0.0:161` on every interface — including the tailnet, so a poller
anywhere on your tailnet can reach it without opening anything to the LAN.
Requests whose community string does not match are dropped without a reply,
so a wrong community is indistinguishable from the agent being off.

| Field | Meaning |
|---|---|
| **Enable SNMP** | Starts/stops the agent in place; no reboot. |
| **Community** | Shared secret for v1/v2c. There is no v3 — treat this as a password sent in clear text and prefer reaching the device over the tailnet. |
| **sysName / sysContact / sysLocation** | Served as `1.3.6.1.2.1.1.{5,4,6}.0`. Free text. |

Each text field is limited to 255 UTF-8 bytes. An enabled agent requires a
nonempty community; if an older installation has an empty community stored,
the agent stays off at boot until a valid one is saved. The four fields and
enable flag are saved together, and existing individual NVS keys are read
for migration.

Only GET and GETNEXT are answered; there is no SET, so nothing can be
changed over SNMP. GETBULK is accepted but returns one successor per
varbind, so bulk walks simply take more round trips.

### What it serves

| MIB | OIDs | Notes |
|---|---|---|
| MIB-II system | `1.3.6.1.2.1.1` | sysDescr carries the firmware version. |
| MIB-II interfaces | `1.3.6.1.2.1.2` | Fixed indices: **1** `eth0`, **2** `wlan0`, **3** `ts0` (Tailscale tunnel). Octet and packet counters on all three. |
| HOST-RESOURCES-MIB | `1.3.6.1.2.1.25` | `hrProcessorLoad.{1,2}` per core (0–100, 5 s window), `hrStorageTable` for internal DRAM and PSRAM, `hrSystemProcesses` for the task count. |
| ENTITY-SENSOR-MIB | `1.3.6.1.2.1.99` | Die temperature, deci-degrees Celsius (`entPhySensorPrecision` = 1, so 508 means 50.8 °C). |
| Private | `1.3.6.1.4.1.99999.1.1.4.0` | `heapMinFreeBytes`, the all-time-low free-heap watermark — the one reading with no standard equivalent. **99999 is not an IANA-assigned enterprise number**; do not grow this tree. |

Interface indices are deliberately fixed rather than derived from lwIP's
`netif_list`, so a graph pointed at ifIndex 2 keeps meaning `wlan0` even
as interfaces come and go. An interface that is down — or that this board
does not have at all, such as `eth0` on a WiFi-only build — reports
`ifOperStatus down` with zero counters rather than disappearing and
renumbering the rows after it.

Quick check from any machine with net-snmp:

```bash
snmpwalk -v2c -c <community> <device-ip> 1.3.6.1.2.1.1        # system
snmpwalk -v2c -c <community> <device-ip> 1.3.6.1.2.1.2.2.1.10 # ifInOctets
snmpget  -v2c -c <community> <device-ip> 1.3.6.1.2.1.25.3.3.1.2.1  # CPU core 0
snmpget  -v2c -c <community> <device-ip> 1.3.6.1.2.1.99.1.1.1.4.1  # temperature
```

## System

| Field | Meaning |
|---|---|
| **Device name** | Friendly name shown in the UI header and `/api`. |
| **Timezone** | Device TZ; a real change flags a pending reboot. |
| **TX power** | 0 = IDF default (≈ 20 dBm), 8–84 in 0.25 dBm steps. Applied live and at boot. |
| **WiFi power save** | On by default (modem sleep, the lower-current choice). With it on, traffic sent *to* the router waits for the uplink AP's next beacon: LAN ping 1–135 ms (average about 50) on the reference router against 1–35 ms (average about 8) with it off, and the same shift on tunnel round trips. Throughput is the same either way. Applied live and at boot. |
| **Anonymous telemetry** | On by default; one toggle in the **About** card opts out. Daily anonymous hash + counters (see README → Telemetry). |
| **SD card logging** | Enable + per-sink (console / SD) log level; the on-device flight recorder. |
| **Firmware update (OTA)** | Manual upload, or polled auto-install window. Optional **beta channel** also offers GitHub pre-releases (off by default = stable releases only). |
| **Encrypted backup / restore** | Export/import the full config, encrypted with a passphrase. |
| **Danger zone** | Reboot, factory reset, reset Tailscale identity. |
