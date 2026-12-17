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
# Small functions inside files too big to build here: copied out of the real
# source (extract_fn FILE NAME), so the shipped code is what runs.
extract_fn() {
	awk -v n="$2" '
		!on && $0 ~ "^[a-z][^;]*[ *]" n "\\(" { on = 1; hit = 1 }
		on { print }
		on && /^}/ { exit }
		END { if (!hit) exit 1 }' "$root/main/$1" ||
		{ echo "run.sh: $2 not found in main/$1" >&2; exit 1; }
}
{
	extract_fn main.c wifi_set_security_floor
	extract_fn web_ui.c parse_debug_bssid
	extract_fn web_ui.c token_equals
	extract_fn web_ui.c session_find_for_req
	extract_fn ota.c parse_version_ex
	extract_fn ota.c prerelease_cmp
	extract_fn ota.c version_cmp
	extract_fn tailscale_mtu.c find_wg_netif
	extract_fn tailscale_mtu.c apply
	extract_fn tailscale_mtu.c tailscale_mtu_update
} > "$out/small_fixes.inc"
${CC:-cc} -std=gnu11 -Wall -Wextra -Werror -g -fsanitize=address,undefined \
	-I"$out" -I"$root/main" -I"$root/tools/host_tests/stubs_route" \
	-I"$root/tools/host_tests" "$root/tools/host_tests/test_small_fixes_prop.c" \
	-o "$out/test_small_fixes_prop"
"$out/test_small_fixes_prop"

# acl.c is compiled into the test itself, against the stubs of tools/verify.
# No warnings here: it defines IPPROTO_*, which the host headers have too.
${CC:-cc} -std=gnu11 -w -g \
	-fsanitize=address,undefined ${ACL_SRC:+-DACL_SRC="\"$ACL_SRC\""} \
	-I"$root/tools/verify/stubs" -I"$root/tools/verify/stubs/esp" -I"$root/components" \
	-I"$root/components/acl/include" -I"$root/tools/host_tests" \
	"$root/tools/host_tests/test_acl_prop.c" -o "$out/test_acl_prop"
"$out/test_acl_prop"
