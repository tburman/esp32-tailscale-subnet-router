#!/bin/sh
# Build and run the host-side unit tests. Needs only a C compiler.
set -eu
root=$(cd "$(dirname "$0")/../.." && pwd)
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -g -fsanitize=address,undefined \
	-I"$root/main" "$root/main/captive_logic.c" \
	"$root/tools/host_tests/test_captive_logic.c" -o "$out/test_captive_logic"
"$out/test_captive_logic"
${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -g -fsanitize=address,undefined \
	-I"$root/main" "$root/main/status_led_logic.c" \
	"$root/tools/host_tests/test_status_led_logic.c" -o "$out/test_status_led_logic"
"$out/test_status_led_logic"
# snmp_agent.c is compiled into the test itself, with ESP-IDF / lwIP /
# FreeRTOS replaced by tools/host_tests/stubs_snmp/.
${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -g -fsanitize=address,undefined \
	-I"$root/tools/host_tests/stubs_snmp" \
	-I"$root/components/snmp_agent/include" \
	"$root/tools/host_tests/test_snmp_ber_prop.c" -o "$out/test_snmp_ber_prop"
"$out/test_snmp_ber_prop"
# Property tests (tools/host_tests/prop.h): PROP_N iterations, PROP_SEED replays.
${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -g -fsanitize=address,undefined \
	-I"$root/main" -I"$root/tools/host_tests" "$root/main/captive_logic.c" \
	"$root/tools/host_tests/test_captive_logic_prop.c" -o "$out/test_captive_logic_prop"
"$out/test_captive_logic_prop"
# lwip_route_hook.c is compiled into the test itself, with lwIP / ESP-IDF /
# FreeRTOS replaced by tools/host_tests/stubs_route/.
${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -g -fsanitize=address,undefined \
	-I"$root/tools/host_tests/stubs_route" -I"$root/main" -I"$root/tools/host_tests" \
	"$root/tools/host_tests/test_route_logic_prop.c" -o "$out/test_route_logic_prop"
"$out/test_route_logic_prop"
# DNS relay parsers + cache: hostile packets, always exact-size buffers (ASan).
${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -g -fsanitize=address,undefined \
	-I"$root/tools/host_tests/stubs" -I"$root/components/dns_relay/include" \
	-I"$root/tools/host_tests" "$root/tools/host_tests/test_dns_relay_prop.c" \
	-o "$out/test_dns_relay_prop"
"$out/test_dns_relay_prop"
# DNS relay worker loop against a simulated upstream: late, lost, forged answers.
${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -g -fsanitize=address,undefined \
    -I"$root/tools/host_tests/stubs" -I"$root/components/dns_relay/include" \
    -I"$root/tools/host_tests" "$root/tools/host_tests/test_dns_worker_prop.c" \
    -o "$out/test_dns_worker_prop"
"$out/test_dns_worker_prop"
# Log capture: live ring, ANSI stripper, pre-crash snapshot. log_capture.c is
# built with tools/host_tests/stubs/log_capture_expose.h force-included, which
# exposes its statics to the test.
${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -g -fsanitize=address,undefined \
	-I"$root/tools/host_tests/stubs" -I"$root/main" -I"$root/tools/host_tests" \
	-include "$root/tools/host_tests/stubs/log_capture_expose.h" \
	"$root/main/log_capture.c" "$root/tools/host_tests/test_log_capture_prop.c" \
	-o "$out/test_log_capture_prop"
"$out/test_log_capture_prop"
