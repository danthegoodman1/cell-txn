#!/usr/bin/env bash
# Run the durable README comparison. Build both plugins against one MySQL
# release. MAIN_PLUGIN_DIR and STACK_PLUGIN_DIR must be absolute paths.
# Usage: bench/compare-revisions.sh out.csv [duration]
set -euo pipefail
out=$(realpath -m "${1:?provide a new output CSV}")
dur=${2:-8s}
cd "$(dirname "$0")/.."
if [[ -e "$out" ]]; then echo "Output already exists: $out" >&2; exit 1; fi
: "${MAIN_PLUGIN_DIR:?set MAIN_PLUGIN_DIR}" "${STACK_PLUGIN_DIR:?set STACK_PLUGIN_DIR}"
for dir in "$MAIN_PLUGIN_DIR" "$STACK_PLUGIN_DIR"; do
	[[ "$dir" = /* && -r "$dir/ha_celltnx.so" ]] || { echo "Invalid plugin directory: $dir" >&2; exit 1; }
done
if cmp -s "$MAIN_PLUGIN_DIR/ha_celltnx.so" "$STACK_PLUGIN_DIR/ha_celltnx.so"; then
	echo "The two plugins are identical" >&2
	exit 1
fi
if [[ -z ${SQLBENCH:-} ]]; then
	work=$(mktemp -d)
	trap 'rm -r "$work"' EXIT
	export SQLBENCH="$work/sqlbench"
	(cd bench/sqlbench && go build -o "$SQLBENCH" .)
fi
sha256sum "$SQLBENCH" "$MAIN_PLUGIN_DIR/ha_celltnx.so" "$STACK_PLUGIN_DIR/ha_celltnx.so"
unset EXTRA PREPARE
export MODES=cell+delta
systems=(innodb main stack)
for clients in 128 8 256 32; do
	export CLIENTS=$clients WORKLOADS=
	if [[ $clients == 8 || $clients == 256 ]]; then
		WORKLOADS="ledger-hot1 ledger-hot0"
	fi
	# Rotate the starting configuration. Each invocation uses a fresh
	# server. The InnoDB invocation tests both isolation levels in order.
	for round in 0 1 2; do
		for i in 0 1 2; do
			system=${systems[(round+i)%3]}
			echo "round=$((round+1)) clients=$clients system=$system"
			case "$system" in
				innodb) export ONLY=innodb PLUGIN_DIR="$STACK_PLUGIN_DIR" LABEL= ;;
				main) export ONLY=celltnx PLUGIN_DIR="$MAIN_PLUGIN_DIR" LABEL=-main ;;
				stack) export ONLY=celltnx PLUGIN_DIR="$STACK_PLUGIN_DIR" LABEL=-stack ;;
			esac
			bench/compare-mysql.sh "$out" "$dur" 1 1
		done
	done
done
# One header plus 4 configurations × (12 + 2 + 2 + 12 workloads) × 3 rounds.
[[ $(wc -l < "$out") == 337 ]]
bench/median.sh "$out"
