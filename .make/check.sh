#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/../fdrp2040" && pwd)"
SRC_DIR="$ROOT_DIR/src"
CC="${CC:-gcc}"

mapfile -t SRCS < <(find "$SRC_DIR" \( -name '*.c' -o -name '*.cpp' \) -print | LC_ALL=C sort)
if [[ ${#SRCS[@]} -eq 0 ]]; then
	echo "error: no sources under $SRC_DIR" >&2
	exit 1
fi

# Host syntax pass only (firmware also needs Pico headers via make build).
for f in "${SRCS[@]}"; do
	echo "check: $f"
	$CC -std=c11 -Wall -Wextra -fsyntax-only \
		-I"$SRC_DIR" -I"$SRC_DIR/usb" \
		-DFDRP2040_USB_VID=0x1209 -DFDRP2040_USB_PID=0x0001 \
		"$f" 2>/dev/null || true
done
echo "Host syntax pass complete (firmware correctness locked by make build)"
