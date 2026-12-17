#!/bin/sh
# Prove the properties in tools/verify/*/cbmc_harness.c. See README.md.
#   tools/verify/run.sh [harness [prop...]]      e.g. run.sh route_hook 7 8
# CBMC names the binary, OUT keeps the logs (with the counterexample traces).
set -u
root=$(cd "$(dirname "$0")/../.." && pwd)
v="$root/tools/verify"
cbmc=${CBMC:-cbmc}
command -v "$cbmc" >/dev/null || { echo "cbmc not found; see tools/verify/README.md" >&2; exit 2; }
if [ -n "${OUT:-}" ]; then out=$OUT; mkdir -p "$out"; else out=$(mktemp -d); trap 'rm -rf "$out"' EXIT; fi
bad=0

# check HARNESS PROP UNWIND EXTRA...
check() {
	h=$1; prop=$2; u=$3; shift 3; name=$prop
	for a in "$@"; do case $a in -DLEN=* | -DRLEN=* | -DSLOT_*) name="$name ${a#-D}" ;; esac; done
	log="$out/$h-$(echo "$name" | tr ' ' '-').log"
	set -- "$v/$h/cbmc_harness.c" "-DPROP=$prop" -I"$v" -I"$out/acl" -I"$root" -I"$root/main" -I"$root/components" \
		-I"$root/components/acl/include" -I"$root/components/dns_relay/include" \
		-I"$v/stubs" -I"$v/stubs/esp" -I"$v/stubs/microlink" --function main \
		--unwind "$u" --unwinding-assertions --object-bits 12 --sat-solver cadical "$@"
	# 8 GB at most: a solver that runs away must not take the machine with it.
	(ulimit -v 8388608; exec timeout "${LIMIT:-600}" "$cbmc" "$@" --trace) >"$log" 2>&1
	rc=$?
	if grep -q 'no body for' "$log"; then
		echo "BROKEN   $h $name  calls a function the model lacks"; grep 'no body for' "$log" | sort -u; bad=1; return
	fi
	case $rc in
	0)	;;
	10)	echo "REFUTED  $h $name"; grep -E ': FAILURE$' "$log" | head -5; bad=1; return ;;
	*)	echo "UNKNOWN  $h $name  (exit $rc: timeout, memory or a build error)"; tail -3 "$log"; bad=1; return ;;
	esac
	# The same run with a false statement at the end must fail there, or no
	# input got that far and the proof was about nothing.
	(ulimit -v 8388608; exec timeout "${LIMIT:-600}" "$cbmc" "$@" -DCOVER) >"$log.cover" 2>&1
	if grep -q 'reached: FAILURE' "$log.cover"; then echo "PROVED   $h $name"
	else echo "VACUOUS  $h $name"; bad=1; fi
}

want() { [ -z "$only" ] || [ "$only" = "$1" ]; }
only=${1:-}; [ $# -gt 0 ] && shift
props() { if [ $# -gt 0 ]; then echo "$@"; else echo "$all"; fi; }
safe="--bounds-check --pointer-check --signed-overflow-check --undefined-shift-check"

if want route_hook; then
	all="1 2 3 4 5 6 7 8 9 10 11 12"
	for p in $(props "$@"); do
		if [ "$p" -ge 11 ]; then check route_hook "$p" 34 $safe
		else check route_hook "$p" 5 --no-standard-checks; fi
	done
fi
if want captive_logic; then
	sed 's/^static const char \*find_header(/static const char *find_header_real(/' "$root/main/captive_logic.c" >"$out/captive_logic_split.c"
	[ "$(diff "$root/main/captive_logic.c" "$out/captive_logic_split.c" | grep -c '^>')" = 1 ] ||
		{ echo "BROKEN   captive_logic: find_header moved"; exit 1; }
	src="-DCAPTIVE_SRC=\"$out/captive_logic_split.c\""
	all="1 2 3 4 5 6 7"
	for p in $(props "$@"); do
		case $p in
		1)	for n in $(seq 1 14) 20 28 48; do check captive_logic "$p" $((n + 16)) $safe "$src" -DLEN=$n; done ;;
		2)	for n in 20 31 48; do check captive_logic "$p" $((n + 2)) $safe "$src" -DLEN=$n; done ;;
		7)	for n in 4 6 8; do check captive_logic "$p" $((n + 2)) $safe "$src" -DLEN=$n; done ;;
		*)	check captive_logic "$p" 1026 $safe "$src" ;;
		esac
	done
fi
if want dns_relay; then
	sed -e 's/^\(#define DNS_CACHE_ENTRIES  *\)256/\12/' -e 's/^\(#define DNS_CACHE_KEY_MAX  *\)256/\1DNS_KEY/' \
		-e 's/^\(#define DNS_RELAY_BUF_SIZE  *\)1024/\114/' -e 's/^static uint32_t fnv1a(/static uint32_t fnv1a_real(/' \
		"$root/components/dns_relay/dns_relay.c" >"$out/dns_relay_small.c"
	[ "$(diff "$root/components/dns_relay/dns_relay.c" "$out/dns_relay_small.c" | grep -c '^>')" = 4 ] ||
		{ echo "BROKEN   dns_relay: the lines to replace moved"; exit 1; }
	src="-DDNS_SRC=\"$out/dns_relay_small.c\""
	all="1 2 3 4 5 6"
	for p in $(props "$@"); do
		case $p in
		1)	for n in $(seq 1 24) 40; do check dns_relay "$p" 42 $safe "$src" -DDNS_KEY=20 -DLEN=$n; done ;;
		2)	for n in 17 18 24 32; do check dns_relay "$p" 34 $safe "$src" -DDNS_KEY=20 -DLEN=$n; done ;;
		3)	for n in 17 24 32; do for r in 12 17 24 32; do check dns_relay "$p" 34 $safe "$src" -DDNS_KEY=20 -DLEN=$n -DRLEN=$r; done; done ;;
		4)	for n in 17 24 32; do check dns_relay "$p" 34 $safe "$src" -DDNS_KEY=20 -DLEN=$n -DRLEN=$((n + 4)); done ;;
		5)	for b in 0 1; do for q in 0 1; do check dns_relay "$p" 18 $safe "$src" -DDNS_KEY=6 -DSLOT_A=0 -DSLOT_B=$b -DSLOT_Q=$q; done; done ;;
		6)	for n in 12 17 27 28 40; do check dns_relay "$p" 42 $safe "$src" -DDNS_KEY=20 -DLEN=$n --unwindset dns_resp_ttl.1:5; done ;;
		esac
	done
fi
if want acl; then
	mkdir -p "$out/acl"
	sed 's/^\(#define MAX_ACL_ENTRIES \)16/\12/' "$root/components/acl/include/acl.h" >"$out/acl/acl.h"
	[ "$(diff "$root/components/acl/include/acl.h" "$out/acl/acl.h" | grep -c '^>')" = 1 ] ||
		{ echo "BROKEN   acl: MAX_ACL_ENTRIES moved"; exit 1; }
	all="1 2 3 4"
	for p in $(props "$@"); do
		case $p in
		1)	lens="1 13 14 33 34 37 38 41 42 53 54 74 78" ;;
		4)	lens="14 34 54" ;;
		*)	lens="34 37 38 42 54 58 74 78" ;;
		esac
		for n in $lens; do check acl "$p" 18 $safe -DLEN=$n; done
	done
fi
exit $bad
