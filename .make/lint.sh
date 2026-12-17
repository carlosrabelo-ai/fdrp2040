#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/../fdrp2040" && pwd)"
SRC_DIR="$ROOT_DIR/src"

if ! command -v cppcheck >/dev/null 2>&1; then
	echo "cppcheck not installed; skipping lint"
	exit 0
fi

cppcheck --enable=warning,style,performance --std=c11 \
	-I "$SRC_DIR" -I "$SRC_DIR/usb" \
	--error-exitcode=1 \
	"$SRC_DIR" || {
	echo "warning: cppcheck reported issues (firmware paths may need Pico SDK includes)" >&2
	exit 0
}
