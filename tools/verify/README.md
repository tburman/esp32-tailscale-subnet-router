# Proofs of firmware logic

`tools/host_tests` tries thousands of random inputs. The harnesses here use
[CBMC](https://github.com/diffblue/cbmc), which looks at every input within the
stated limits and either proves a property or prints an input that breaks it.
They compile the firmware's own source files; only the platform around them is
modelled.

```sh
tools/verify/run.sh                  # everything, several minutes
tools/verify/run.sh route_hook 7 8   # one harness, some properties
```

Needs `cbmc` (written with 6.11.0) in `PATH`, or its path in `CBMC`. `OUT=dir`
keeps the logs, `LIMIT` is the number of seconds per run (600). Each solver may
use 8 GB of memory. ESP-IDF is not needed.

| verdict | meaning |
|---|---|
| `PROVED` | No input within the limits breaks it. |
| `REFUTED` | The log has the input that does, step by step. |
| `UNKNOWN` | Out of time or memory. Says nothing about the code. |
| `VACUOUS` | The assumptions rule out every input, so a proof would be worthless. |
| `BROKEN` | The harness no longer fits the source. |

Except for `route_hook` 1 to 10, every run also proves that the code reads and
writes only inside its buffers and has no undefined overflow or shift.

## route_hook: which way a packet goes (`main/lwip_route_hook.c`)

For any settings, interfaces, addresses, peers and resolvers.

| | property |
|---|---|
| 1 | With an exit node, a client's packet to a public address never leaves through the uplink. |
| 2, 3 | Nor does one to a tailnet peer, or to the rest of 100.64.0.0/10 apart from the uplink's own services. |
| 4 | Nor one to an accepted route. |
| 5 | While the sign-in window is open the sign-in page can be reached. |
| 6 | The hook and the guard behind it agree. |
| 7, 8 | The route lookup page names the interface a packet really takes, for a client and for the router itself. |
| 9 | The tunnel's own packets never go into the tunnel. |
| 10 | The router's lookups reach the uplink's resolver outside the tunnel. |
| 11 | An accepted route is found exactly when one covers the address. |
| 12 | An address counts as a peer exactly when it is in the list, or the list is unknown. |

## captive_logic: sign-in pages (`main/captive_logic.c`)

| | property |
|---|---|
| 1, 2 | Whatever a portal answers, the sign-in address is empty or an http(s) URL without characters that could break out of the web page. |
| 3 | No step leaves a broken state. |
| 4 | Windows that open by themselves stay within the hourly limit. |
| 5 | A window only opens by itself for a portal, and if the settings allow it. |
| 6 | It is shut after a disconnect, after its time, and when closed by hand, which is remembered. |
| 7 | A header's value lies inside the headers. |

3 to 6 start from any valid state and take one step, so they hold after any
number of steps.

## dns_relay: DNS packets and cache (`components/dns_relay/dns_relay.c`)

| | property |
|---|---|
| 1 | Reading a query never leaves the packet. |
| 2 | A question ends inside the packet, right after its name, type and class. |
| 3 | An answer is only accepted with the id and the question that were sent. |
| 4 | The right answer is accepted. |
| 5 | The cache gives back the same bytes for the same question, with the client's id, until they expire, and never those of another question. |
| 6 | The time an answer is kept is within its limits. |

## acl: the firewall (`components/acl/acl.c`)

| | property |
|---|---|
| 1 | Any bytes get a verdict; an empty list decides nothing. |
| 2, 3 | The first rule that covers a packet decides, and that rule is counted. A rule on ports covers every packet that has ports. |
| 4 | Only IPv4 is judged. |

## Limits

- Packets have the lengths listed in `run.sh`, not every length.
- Tables are smaller: 2 firewall rules instead of 16, 2 cache slots instead of
  256. `captive_logic` 7 covers header blocks of up to 8 bytes and names of up
  to 2; 1 and 2 build on it. The random tests use the real sizes.
- Tasks, locks, timing and lwIP itself are outside. `route_hook` has lwIP's
  `ip4_route()` copied by hand.
- `verify.h` has its own `memcpy`: the one in cbmc 6.11.0 loses bytes when an
  unknown number of them is copied into a struct member.

## Adding one

Add a `PROP` to the harness and its run to `run.sh`. Then break the source on
purpose and see that the property is refuted.
