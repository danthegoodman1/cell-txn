#!/usr/bin/env bash
# Print the median rate for each configuration and request latency and
# retries from the lower median run. Historical CSVs counted completions.
# Usage: bench/median.sh results.csv
set -euo pipefail
export LC_ALL=C
prefix=system,workload,warehouses,theta,disjoint,clients,think_ms,commits_per_s
legacy=$prefix,retries_per_txn,p50_ms,p99_ms,errors
current=$prefix,retries_per_request,p50_ms,p99_ms,errors,hot,commits,rolled_back,rejected,retries,elapsed_s,completed_per_s
case "$(head -n 1 "$1")" in
	"$legacy") fields=12; unit=completed/s ;;
	"$legacy,hot") fields=13; unit=completed/s ;;
	"$current") fields=19; unit=commits/s ;;
	*) echo "unknown sqlbench CSV header" >&2; exit 1 ;;
esac
# Reject the whole file before printing a partial comparison.
awk -F, -v fields="$fields" '
function agrees(rate, count, seconds,    diff) {
	diff = rate - count / seconds
	return rate ~ /^[0-9]+([.][0-9]+)?$/ && diff > -0.000001 && diff < 0.000001
}
function valid(    i, n) {
	if (NF != fields || $12 != "0" || $8 !~ /^[0-9]+([.][0-9]+)?$/) return 0
	if (fields < 19) return 1
	for (i = 14; i <= 17; i++) if ($i !~ /^[0-9]+$/) return 0
	n = $14 + $15 + $16
	return n > 0 && $18 ~ /^[0-9]+([.][0-9]+)?$/ && $18 > 0 && agrees($8, $14, $18) && agrees($19, n, $18)
}
NR > 1 && !valid() {
	print "invalid, mixed or failed sqlbench run at line " NR > "/dev/stderr"; exit 1
}' "$1"
tail -n +2 "$1" | awk -F, '{ print $0 (NF < 13 ? "," : "") }' | sort -t, -k1,7 -k13,13 -k8,8n | awk -F, -v unit="$unit" '
function flush() {
	if (n == 0) return
	m = n % 2 ? r[(n + 1) / 2] : (r[n / 2] + r[n / 2 + 1]) / 2
	shape = wl == "tpcc" ? "wh=" wh : wl == "users" ? "theta=" th " disjoint=" dj : "hot=" hot
	printf "%-32s %-6s %-26s think=%s clients=%-3s %8.0f %s  retries/request %.2f  request p99 %6.2f ms  spread %.0f%%  (n=%d)\n",
		sys, wl, shape, tk, cl, m, unit, t[int((n + 1) / 2)], p99[int((n + 1) / 2)], (m > 0 ? 100 * (r[n] - r[1]) / m : 0), n
	n = 0
}
{
	key = $1 FS $2 FS $3 FS $4 FS $5 FS $6 FS $7 FS $13
	if (key != last) { flush(); last = key; sys = $1; wl = $2; wh = $3; th = $4; dj = $5; cl = $6; tk = $7; hot = $13 }
	# Use raw counts to avoid rounding the three-decimal ratio twice.
	n++; r[n] = $8; t[n] = NF == 19 ? $17 / ($14 + $15 + $16) : $9; p99[n] = $11
}
END { flush() }'
