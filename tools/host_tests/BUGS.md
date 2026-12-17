# Host-testable bugs → property tests

Every `### Fixed` bullet in CHANGELOG.md (and the fork's own fix commits) is
triaged below. Classes:

- **(a)** host-testable now: pure logic already in a `.c` file that compiles on
  a PC with small stubs.
- **(b)** host-testable after extracting a pure function (named, with the size
  of the extraction).
- **(c)** needs the device or network timing (why is given).
- **(d)** docs / UI text only.

Bullets marked *microlink* concern the `external/microlink` submodule, a
separate project that is out of scope here.

## Tests written

| test | property | bug it catches |
|---|---|---|
| `test_captive_logic_prop.c` / `classify_truncated_location` | For any Location line cut off before its newline, nothing is accepted as the URL. | 61df71f "keep long sign-in page addresses": the pre-fix `find_header` treated the unterminated last line as a header. **Shown:** compiling `git show 61df71f^:main/captive_logic.c` with this test fails at `PROP_SEED=0x5eee` ("url[0] == '\0'"), while the existing example test passes on that same code. |
| `test_captive_logic_prop.c` / `classify_garbage` | For any bytes, `captive_classify` stays inside the buffer (ASan), returns a known verdict, and only hands out a NUL-terminated, well-formed http(s) URL with no quoting or markup characters, inside the caller's buffer. | The hostile-portal handling of captive_logic.c (URL from an untrusted network rendered as a link). |
| `test_captive_logic_prop.c` / `classify_roundtrip` | Any complete, safe absolute URL up to the caller's buffer in a Location line comes back unchanged. | Guards the parser's completeness; the 384-byte half of 61df71f is caught by the existing 633-byte example test (a fixed constant is not a property), and by `classify_truncated_location` for the cut-off line. |
| `test_captive_logic_prop.c` / `classify_hostile_location` | Whatever a portal puts in Location, the accepted URL is always a safe absolute http(s) URL. | Same, plus the javascript:/relative-path rejection. |
| `test_captive_logic_prop.c` / `window_invariants` | Over any sequence of probes, uplink changes, ticks, manual opens and closes: a window exists only with an uplink, never outlives `CAPTIVE_WINDOW_MS` past a tick, at most `CAPTIVE_AUTO_MAX` automatic windows open in any hour, and `portal_url` is always terminated. | The bypass is traffic leaving the tunnel, so its bounds are a security property (CAPTIVE_AUTO_MAX, window time). |

## Tests written (log capture, DNS relay, SNMP)

| test | property | bug it catches |
|---|---|---|
| `test_log_capture_prop.c` / `log_capture_ansi_stripper` | Whatever the log hook is fed (any bytes, with ESC runs, NUL-free and %-free for the printf), the ring holds exactly the ANSI-stripped text plus the guaranteed trailing newline. | 95f476e "live ESP_LOG capture ring": the stripper must consume exactly `ESC [ ... m` and nothing else. **Shown:** hand mutation (keep the ESC but not the 'm' terminator: `if (0) r++`) fails at seed `0x5eef` under ASan/UBSan. |
| `test_log_capture_prop.c` / `log_capture_live_ring` | Over any sequence of appends and reads of any size: a read is the newest suffix of the whole appended stream, in order, no byte duplicated, at most `min(capacity, out_size-1)` bytes, NUL-terminated. | 95f476e ring wrap logic (`log_capture_read` start computation). **Shown:** hand mutation `start = s_head` (ignore count) fails at seed `0x5eed`. |
| `test_log_capture_prop.c` / `log_capture_precrash_tail` | For any valid RTC ring and any sequence of panic writes, next boot's snapshot is exactly the newest `min(count, out_size-1)` bytes in ring order. | 9059af7 "capture IDF panic output into pre-crash ring": the wrap-around copy at boot. **Shown:** hand mutation `start = s_precrash.head` (ignore the wrap) fails at seed `0x5eed`. |
| `test_log_capture_prop.c` / `log_capture_hostile_ring` | Whatever RTC RAM holds after a brown-out (random magic, head, count), init reads only inside the ring (ASan) and accepts it only when magic, count and head are consistent. | 9059af7: the magic/count/head validity checks before the snapshot copy. |
| `test_log_capture_prop.c` / `log_capture_garbage_magic` | A ring whose magic is anything but the expected value is ignored at boot. | Same. |
| `test_dns_relay_prop.c` / `question_len`, `is_std_query`, `query_to_cache`, `resp_ttl`, `cache_roundtrip`, `cache_no_cross_key` | For any packet bytes and length, the DNS parsers stay inside `[p, p+len)` (exact-size buffers, ASan) and return values that fit; a cached answer comes back only for its own question and never past its TTL. | 101 "DNS relay crash-loops at boot under verbose logging" (0.1.16, stack overflow fixed in 557c07a). The 8 KB stack overflow itself is not reproducible on the host, so the properties cover the parser bounds instead. `DNS_PROP_STRICT=1` also runs `question_len_truncated`, an open finding. |
| `test_snmp_ber_prop.c` / `enc_str_stays_in_bounds` (+ `enc_str_exact`, `u32_roundtrip`, `len_roundtrip`, `tlv_bounded`, `dec_oid_bounded`, `oid_roundtrip`, `oid_x690_example`, `dec_oid_rejects_bad_subid`, `enc_oid_refuses_unencodable`, `seq_hdr`, `pdu_garbage`, `requests_walk_the_mib`) | Whatever the string pointer and capacity, `ber_enc_str` never reads past the string object or writes past `out[0..cap)`, and returns 0 or a length ≤ cap; a successful encode is exactly one OCTET STRING carrying the whole string; the decoder never writes past `outcap` on arbitrary datagrams. | a587cd3 "bound `ber_enc_str` to the output capacity": the pre-fix code computed `strlen(s)` before checking the capacity. **Shown:** `a587cd3^` is ~300 commits old with a different `process_pdu` signature, so the fix was reverted by hand in a temp copy (`int slen = (int)strlen(s); ... int tot = 1+llen+slen; if (cap < tot) return 0;`) -> ASan heap-buffer-overflow READ of size 146 at seed `0x5eee` (`snmp_agent.c:496`). |

## Tests written (routing)

`test_route_logic_prop.c`. **Shown:** each property fails on a mutated or older `lwip_route_hook.c`.

| property | what it says | bug it catches |
|---|---|---|
| `exit_node_fails_closed` | Whatever state the tunnel is in, a client's packet to a known tailnet peer, an accepted route or (with an exit node) a public address never leaves through the uplink, apart from the sign-in and LAN-bypass exceptions. Ordinary traffic is not dropped. | Row 03. Fails when `uplink_forbidden()` always says no, and when any one of its rules is removed. |
| `cgnat_uplink_exception` | The uplink's own resolver and DHCP server in 100.64/10 stay out of the tunnel; tailnet peers stay in it. | Row 50 (16b83a1). |
| `find_wg_identity` | Only a netif named "wg" with an address is the tunnel. | Row 55 (a98fb1e). |
| `lan_bypass_never_down` | LAN bypass only picks an interface that is up. | Row 56 (d2b171a). |
| `addr_classes`, `onlink_longest` | Address ranges are exact; the longest matching prefix wins. | Guards the arithmetic the rest stands on. |

## Tests written (small functions in big files)

`test_small_fixes_prop.c`. `run.sh` copies each function out of the real source at build time. **Shown:** each property fails with its old bug put back.

| property | what it says | bug it catches |
|---|---|---|
| `wifi_floor_follows_password` | An open network is joined when the entry has no password, and only then. | Row 04. |
| `debug_bssid_exact` | Six hex pairs with colons come back as they are; one character off is refused. | Row 61. |
| `session_survives_other_cookies`, `session_needs_its_own_cookie` | Whatever other cookies come along, the session in the first 512 bytes is found; an expired, wrong, cut or differently named one never is. | Row 70. |
| `version_order`, `version_order_any_text` | Releases sort as SemVer says, and any text at all still sorts consistently. | Row 108. |
| `mtu_told_to_clients_fits` | The segment and packet sizes told to clients fit through the tunnel. | Row 77. |

## Tests written (firewall)

| test | property | bug it catches |
|---|---|---|
| `test_acl_prop.c` / `port_rule_sees_fragments`, `first_match_wins`, `any_bytes` | A rule on ports sees every packet that has ports and no other; the first matching rule of a full list decides and is counted; no read outside the packet. | First one fails on the `acl.c` before the fragment fix. |

`tools/verify` proves more about the routing, the sign-in logic, the DNS relay and
the firewall, see its README.

## Bugs found by these tests

| where | bug | test |
|---|---|---|
| `components/dns_relay/dns_relay.c` `worker_task` | After an upstream timeout the worker kept its socket and took the next packet on it, the late answer to the old question, for the answer to the new one: wrong answer to the client, and cached under the wrong name. It stayed one answer behind from then on. **Fixed:** an answer has to come from the resolver and match the id and the question. | `test_dns_worker_prop.c` (all three properties failed before) |
| `main/log_capture.c` `__wrap_panic_print_hex` | Shifted the value to 0 before passing it on, so every hex value of a crash dump read `00000000` on the serial console (the web log was right). **Fixed.** | `panic_hex_reaches_console_and_ring` |
| `components/dns_relay/dns_relay.c` `dns_resp_ttl` | Read the header of a response shorter than one: stale bytes, no crash. **Fixed.** | `resp_ttl_short` |
| `main/tailscale_mtu.c` `tailscale_mtu_update` | The packet size reported to clients was 20 bytes above the tunnel's (1300, not 1280), so packets of 1281 to 1300 bytes that may not be fragmented were dropped, with a notice from lwIP that names no size. **Fixed.** | `mtu_told_to_clients_fits` |
| `main/web_ui.c` `session_find_for_req` | Took the first cookie whose name only ends in `ts_session` for its own, so another app's cookie on the same address could log the operator out. **Fixed.** | `session_survives_other_cookies` |
| `components/acl/acl.c` `acl_check_packet` | A rule on ports did not see a TCP packet whose first fragment was shorter than the 20-byte TCP header, so a sender could get past a deny rule by cutting it short. Later fragments had their data taken for ports. Found by `tools/verify` acl 2 and 3. **Fixed.** | `acl_port_rule_sees_fragments` |
| `main/lwip_route_hook.c` `__wrap_ip4_route_src_hook` | With an exit node, the router's own lookups went into the tunnel when the uplink's resolver has a private address outside the WiFi's subnet, so the control plane's name could not be resolved. Found by `tools/verify` route_hook 10. **Fixed.** | `resolver_stays_outside_tunnel` |
| `main/lwip_route_hook.c` `route_explain` | The route lookup page named another interface than the one a packet takes in several cases, such as before the tunnel exists. Found by `tools/verify` route_hook 7 and 8. **Fixed.** | `lookup_page_tells_the_truth` |
| `components/dns_relay/dns_relay.c` `dns_question_len` | Accepted a question cut off inside the name and took label bytes for type and class: length 17 with `p[12]=4` gave 5. Harmless, as both uses compare the same bytes. **Fixed.** | `question_len_truncated` |
| `components/snmp_agent/snmp_agent.c` `ber_dec_oid` | Split the first octet with / 40 and % 40, so OIDs from 2.40 up were read as 3.x to 6.x, with an extra arc from 2.48. Accepted a padded subidentifier and let one above 32 bits wrap to another number. The MIB holds only 1.3 OIDs, so no answer is known to have been wrong. **Fixed.** | `dec_oid_bounded`, `oid_roundtrip`, `oid_x690_example`, `dec_oid_rejects_bad_subid` |
| `components/snmp_agent/snmp_agent.c` `ber_enc_oid` | Wrote into a 128-byte stack buffer without a bound. Not reachable with OIDs of at most `MAX_OID` arcs, which is all the callers pass. **Fixed:** the buffer is sized from `MAX_OID` and longer OIDs are refused. | `enc_oid_refuses_unencodable` (stack overflow under ASan before) |
| `components/snmp_agent/snmp_agent.c` `ber_put_len` | Wrote only the low 16 bits of a length of 0x10000 or more. Not reachable with the current buffers. **Fixed:** refused. | `len_roundtrip` |

## Triage

| # | version | bug (one line) | class | test |
|---|---|---|---|---|
| 00 | unreleased | Sign-in pages on hotel/airport Wi-Fi (captive portal) | (a) partly: `captive_logic.c` (see above); the socket/task half is (c) | `test_captive_logic_prop.c` |
| 01 | unreleased | Web UI stays zoomed after sign-in on iPhone; reboot banner below nav | (d) UI/CSS | |
| 02 | unreleased | OTA over Wi-Fi stops with "recv failed" while the partition is erased | (c) needs a real socket that stalls for seconds during flash erase | |
| 03 | unreleased | Exit node fails closed while the tunnel is down | (b) `uplink_forbidden()` / route decision in `main/lwip_route_hook.c` (~40 lines to separate the address checks from lwIP), security-relevant | `test_route_logic_prop.c` |
| 04 | unreleased | Networks without a password can be joined | (b) `wifi_set_security_floor()` in `main/main.c`, copied out by `run.sh` | `test_small_fixes_prop.c` |
| 05 | unreleased | Wi-Fi scan works while no saved network is in range | (c) driver state during a connect attempt | |
| 06 | unreleased | 431 "Header fields are too long" for long headers (#25) | (c) httpd configuration (`max_req_hdr_len`), needs the HTTP server | |
| 07 | unreleased | Config guide: hostname goes to the uplink's DHCP server only | (d) docs | |
| 08 | 0.1.44 | NAT type misreported as symmetric | *microlink* | |
| 09 | 0.1.44 | README: tunnels use the standard WireGuard handshake | (d) docs | |
| 10 | 0.1.43 | Home relay region marked to avoid is given up | *microlink* | |
| 11 | 0.1.43 | Replacement home region announced right away | *microlink* | |
| 12 | 0.1.42 | Relay region is the closest from the first measurement | *microlink* | |
| 13 | 0.1.42 | Configured default relay region takes effect | *microlink* | |
| 14 | 0.1.42 | Regions that cannot be a home relay are not picked | *microlink* | |
| 15 | 0.1.42 | Later relay-region changes follow the official rule; netcheck threshold 10 ms | *microlink* | |
| 16 | 0.1.41 | Tunnel up ~20 s sooner after boot or uplink change | *microlink* | |
| 17 | 0.1.41 | Unchanged relay map is not measured again | *microlink* | |
| 18 | 0.1.41 | Relay reconnects resume the TLS session | *microlink* | |
| 19 | 0.1.41 | Peer cache in flash written only when a peer changes | *microlink* | |
| 20 | 0.1.40 | A tailnet address is refused as a peer's endpoint | *microlink* | |
| 21 | 0.1.40 | A cookie reply no longer moves a peer's endpoint | *microlink* | |
| 22 | 0.1.40 | WireGuard netif link flag set on the TCPIP thread | *microlink* | |
| 23 | 0.1.40 | DERP TLS contexts freed before re-init | *microlink* | |
| 24 | 0.1.40 | Input checks on STUN, relay and key expiry | *microlink* | |
| 25 | 0.1.40 | Idle log a tenth of what it was | (d) log verbosity | |
| 26 | 0.1.39 | WireGuard handshakes/keepalives from the TCPIP thread | *microlink* | |
| 27 | 0.1.39 | A stale direct endpoint is given up after 30 s | *microlink* | |
| 28 | 0.1.38 | Uplink roams no longer corrupt the heap and reboot | *microlink* | |
| 29 | 0.1.38 | Tunnel handle withdrawn before the tunnel is torn down | (c) lifecycle/ordering between tasks, reproduced with the burst hook | |
| 30 | 0.1.38 | WireGuard packets encrypted in place | *microlink* | |
| 31 | 0.1.37 | A control connection stalled mid-frame given up after 5 s | *microlink* | |
| 32 | 0.1.37 | WireGuard netif joins/leaves lwIP on the TCPIP thread | *microlink* | |
| 33 | 0.1.37 | A tunnel stop that times out leaves the instance out of service | (c) timeout path with a stuck task | |
| 34 | 0.1.36 | The relay region reported is the one actually used | *microlink* | |
| 35 | 0.1.36 | A peer that silently lost its session gets a new handshake after 15 s | *microlink* | |
| 36 | 0.1.35 | Two tasks can no longer encrypt under the same nonce | *microlink* | |
| 37 | 0.1.35 | Noise handshake reply bounds-checked | *microlink* | |
| 38 | 0.1.35 | A dead control connection noticed at once, not after 120 s | *microlink* | |
| 39 | 0.1.34 | Relay (DERP) connection verifies the relay's TLS certificate | *microlink* | |
| 40 | 0.1.34 | WireGuard transport/handshake state checked as the protocol says | *microlink* | |
| 41 | 0.1.34 | Relay region is the closest measured one | *microlink* | |
| 42 | 0.1.34 | WireGuard packets go only to DISCO-confirmed addresses or the relay | *microlink* | |
| 43 | 0.1.33 | Wi-Fi power save switch | (d) setting | |
| 44 | 0.1.32 | Logging no longer on the WireGuard data path | *microlink* | |
| 45 | 0.1.32 | A hand-typed default route brings the exit-node DNS service with it (#18) | (c) needs the live netif/route table and the DNS server start | |
| 46 | 0.1.32 | OOM start no longer asserts and reboots; stop during start | (c) allocation failure and task interleaving | |
| 47 | 0.1.32 | Exit-node throughput wording | (d) docs | |
| 48 | 0.1.31 | The router can offer itself as an exit node (#18) | (c) advertises routes to the control plane | |
| 49 | 0.1.31 | Internal RAM no longer collapses with exit-node traffic | *microlink* | |
| 50 | 0.1.30 | A CGNAT uplink no longer has its traffic captured by the tunnel (#17) | (b) `ip_in_cgnat()` + the uplink exception in `main/lwip_route_hook.c` (commit 16b83a1) | `test_route_logic_prop.c` |
| 51 | 0.1.30 | Reconnect shortly after connect leaked the instance | *microlink* | |
| 52 | 0.1.30 | Route supervisor no longer works on an instance being torn down | (c) two tasks and a lifetime; the supervisor is timer-driven | |
| 53 | 0.1.29 | Web endpoints can no longer vanish silently | (c) httpd registration at boot (the table size and `reg_uri()` logging); one handler per endpoint | |
| 54 | 0.1.29 | No more `/favicon.ico` 404s | (d) UI asset | |
| 55 | 0.1.29 | A CGNAT uplink no longer mistaken for the tunnel | (b) `netif_is_wg()` by name (commit a98fb1e) | `test_route_logic_prop.c` |
| 56 | 0.1.29 | LAN bypass no longer routes into a down interface | (b) `find_onlink_netif()` link-up filter (commit d2b171a) | `test_route_logic_prop.c` |
| 57 | 0.1.28 | SNMP identifies the `wg` netif by name | (c) needs a live netif list; the name test itself is one line | |
| 58 | 0.1.28 | A stored empty SNMP community disables the listener; one NVS blob | (c) NVS + task start; the "empty community means disabled" decision is trivial | |
| 59 | 0.1.28 | SNMP settings: four-field form, 255-byte limit, BER varbind buffer | (a) the BER half: `ber_enc_str` etc. in `components/snmp_agent/snmp_agent.c` | `test_snmp_ber_prop.c` |
| 60 | 0.1.28 | SNMP task leaves the receive loop once disabled | (c) socket closed under the loop | |
| 61 | 0.1.28 | Radio debug rejects malformed BSSIDs | (b) `parse_debug_bssid()` in `main/web_ui.c`, copied out by `run.sh` | `test_small_fixes_prop.c` |
| 62 | 0.1.28 | Read-only SNMPv1/v2c agent | (c) feature | |
| 63 | 0.1.28 | `CONFIG_LWIP_MAX_SOCKETS` 24 → 26 | (c) build config | |
| 64 | 0.1.28 | CPU-temperature sampler reads through `snmp_agent_chip_temp_c()` | (c) sensor handle | |
| 65 | 0.1.27 | No reboot when the uplink changes channel | (c) Wi-Fi driver events and AP reconfiguration | |
| 66 | 0.1.27 | One Hostinfo builder | *microlink* | |
| 67 | 0.1.26 | Every reconnect leaked ~15 KB of PSRAM | *microlink* | |
| 68 | 0.1.25 | Two Tailscale connect tasks could rebuild the same instance | (c) task race; verified with the burst hook | |
| 69 | 0.1.25 | Reconnect could crash, ~650 KB PSRAM per reconnect | *microlink* | |
| 70 | 0.1.25 | Long Cookie headers logged the operator out | (b) `session_find_for_req()` and `token_equals()` in `main/web_ui.c`, copied out by `run.sh` | `test_small_fixes_prop.c` |
| 71 | 0.1.25 | `ap_connect`/`connect_count` are `volatile` | (c) data race between Wi-Fi events, web server and telemetry | |
| 72 | 0.1.24 | AP subnet advertised by default | (c) route advertisement to the control plane | |
| 73 | 0.1.24 | `sdkconfig.defaults` pins lwIP limits | (c) build config | |
| 74 | 0.1.23 | Admin console lost the client version after a reconnect | *microlink* | |
| 75 | 0.1.22 | Endpoint updates only when the endpoints changed | *microlink* | |
| 76 | 0.1.22 | One PONG per PING, back to its source | *microlink* | |
| 77 | 0.1.22 | Exit-node bulk downloads no longer black-hole | (b) `tailscale_mtu_update()` in `main/tailscale_mtu.c`, copied out by `run.sh` | `test_small_fixes_prop.c` |
| 78 | 0.1.21 | DISCO probing backs off like `tailscaled` | *microlink* | |
| 79 | 0.1.21 | One X25519 per peer, not per DISCO packet | *microlink* | |
| 80 | 0.1.21 | A dual-homed peer no longer forces a handshake every 3 s | *microlink* | |
| 81 | 0.1.20 | Client version (`Hostinfo.IPNVersion`) | *microlink* | |
| 82 | 0.1.20 | Netmap-buffer allocation failures are explicit | *microlink* | |
| 83 | 0.1.20 | One-line DISCO summary | *microlink* | |
| 84 | 0.1.20 | DISCO/WireGuard manager budgets its work | *microlink* | |
| 85 | 0.1.20 | `/key` sends the real capability version | *microlink* | |
| 86 | 0.1.20 | Refused registrations say why | *microlink* | |
| 87 | 0.1.20 | Peers removed by the control plane disappear immediately | *microlink* | |
| 88 | 0.1.20 | Selecting an exit node no longer black-holes AP clients | (c) live default route and netif state | |
| 89 | 0.1.20 | Stale crash signatures are not re-sent | (c) the fix is in `app_main()`: a boot without a coredump erases the saved signature. Needs a real coredump partition; telemetry also has no endpoint in this fork | |
| 90 | 0.1.19 | A dead DERP relay connection recovers | *microlink* | |
| 91 | 0.1.19 | ACL revocation reaches the device | *microlink* | |
| 92 | 0.1.19 | Large MapResponses no longer corrupt the stream | *microlink* | |
| 93 | 0.1.19 | Control-plane map-stream watchdog | *microlink* | |
| 94 | 0.1.19 | `DISCO decrypt failed` names sender and path | *microlink* | |
| 95 | 0.1.19 | Per-cause reconnect counters | (d) diagnostics | |
| 96 | 0.1.19 | netcheck home-DERP override | *microlink* | |
| 97 | 0.1.18 | Headscale works end-to-end | *microlink* | |
| 98 | 0.1.18 | Netmap via the streaming long-poll | *microlink* | |
| 99 | 0.1.18 | First-boot AP is discoverable | (d) default SSID | |
| 100 | 0.1.16 | Exit node establishes reliably | *microlink* | |
| 101 | 0.1.16 | DNS relay no longer crash-loops at boot | (a) the DNS parsers in `components/dns_relay/dns_relay.c` (`dns_question_len`, `dns_is_std_query`, `dns_resp_ttl`) | `test_dns_relay_prop.c` |
| 102 | 0.1.16 | Firmware-update check on the beta channel parses | (c) not a version bug: the `/releases` answer outgrew the 32 KB download buffer. Needs the real answer over the network | |
| 103 | 0.1.9 | Source-NAT advertised routes | (c) feature | |
| 104 | 0.1.9 | Subnet prefix in the Status cards | (d) UI | |
| 105 | 0.1.9 | Factory-reset dialog recommends a backup | (d) UI | |
| 106 | 0.1.9 | Project logo in the header | (d) UI | |
| 107 | 0.1.9 | Mascot in the Support card | (d) UI | |
| 108 | 0.1.9 | OTA version compare is pre-release-aware | (b) `parse_version_ex()` / `version_cmp()` in `main/ota.c`, copied out by `run.sh` | `test_small_fixes_prop.c` |
| 109 | 0.1.8 | OTA beta channel | (d) setting | |
| 110 | 0.1.7 | OTA updates are durable (mark the image valid) | (c) needs an OTA partition | |
| 111 | 0.1.7 | OTA downloads from GitHub Releases succeed | (c) HTTP buffer against a real release asset | |
| 112 | 0.1.7 | A failed OTA no longer crashes | (c) install path | |
| 113 | 0.1.7 | Crash signatures are debuggable | (d) diagnostics | |
| 114 | 0.1.7 | AP channel read-only, follows the uplink | (c) radio | |
| 115 | 0.1.7 | microlink on one maintained line | *microlink* | |
| 116 | 0.1.7 | Telemetry hardened (integrity check on the hash) | (c) a fixed SHA-256 recipe the collector has to match; nothing to vary. Telemetry has no endpoint in this fork | |
| 117 | 0.1.7 | Headscale does not work | *microlink* | |
| 118 | 0.1.7 | Carried over: single radio channel realign after a roam | (c) radio | |

*(Rows 119–133 of CHANGELOG are features/limitations from 0.1.0, not Fixed bullets.)*

## Fork fix commits (captive-portal branch)

| commit | summary | class |
|---|---|---|
| 61df71f | keep long sign-in page addresses; a cut-off Location line is not the address | (a) `test_captive_logic_prop.c` / `classify_truncated_location` (fails pre-fix at seed `0x5eee`) |
| 1cf60a7 | OTA: keep receiving through timeouts while the partition is erased | (c) socket timing |
| c897972 / 7f4d63c / 615dcab | UI text, button feedback, iPhone zoom | (d) |
| a3fece4 | one HTTP header limit for every build (2048 B) | (c) httpd config |
| 829c3d3 | exit node fails closed while the tunnel is down | (b) route decision, as row 03 |
| 16b83a1 | keep the uplink's own CGNAT addresses out of the tunnel (#17) | (b) as row 50 |
| a98fb1e | identify the WireGuard netif by name | (b) as row 55 |
| d2b171a | LAN bypass must not steer into a down netif | (b) as row 56 |
| e3320b5 | serialize connect/disconnect, tolerate long Cookie headers, volatile flags | (b) for `token_equals()` (row 70); the rest (c) |
| a587cd3 | bound `ber_enc_str` to the output capacity | (a) `test_snmp_ber_prop.c` |
| 81174b6 | auto tunnel MTU 1280 unconditionally | (b) `main/tailscale_mtu.c` |
