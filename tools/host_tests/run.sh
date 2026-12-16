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
