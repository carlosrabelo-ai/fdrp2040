#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BIN_DIR="$REPO_ROOT/bin"
BINARY_NAME="${BINARY_NAME:-fdrp2040}"
UF2="$BIN_DIR/${BINARY_NAME}.uf2"
HELPER="$BIN_DIR/$BINARY_NAME"

MOUNT="${1:-${UF2_MOUNT:-}}"

if [[ ! -f "$UF2" ]]; then
	echo "error: missing UF2: $UF2" >&2
	echo "hint:  run make build first" >&2
	exit 1
fi

if [[ -z "$MOUNT" ]]; then
	echo "No UF2 mount path provided."
	echo "Usage:"
	echo "  make flash UF2_MOUNT=/media/\$USER/RPI-RP2"
	echo "  make run -- /media/\$USER/RPI-RP2"
	echo "UF2 ready at: $UF2"
	exit 0
fi

if [[ ! -d "$MOUNT" ]]; then
	echo "error: mount path is not a directory: $MOUNT" >&2
	exit 1
fi

if [[ -x "$HELPER" ]]; then
	exec "$HELPER" "$MOUNT"
fi

cp -f "$UF2" "$MOUNT/"
echo "Copied $UF2 → $MOUNT/"
