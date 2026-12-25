#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/../fdrp2040" && pwd)"
REPO_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SRC_DIR="$ROOT_DIR/src"
QCBOR_DIR="$REPO_ROOT/third_party/qcbor"
CC="${CC:-gcc}"

mapfile -t SRCS < <(find "$SRC_DIR" \( -name '*.c' -o -name '*.cpp' \) -print | LC_ALL=C sort)
if [[ ${#SRCS[@]} -eq 0 ]]; then
	echo "error: no sources under $SRC_DIR" >&2
	exit 1
fi

CFLAGS=(
	-std=c11 -Wall -Wextra -Wpedantic -fsyntax-only
	-I"$SRC_DIR" -I"$SRC_DIR/usb"
	-I"$QCBOR_DIR/inc" -I"$QCBOR_DIR/src"
	-DUSEFULBUF_DISABLE_ALL_FLOAT
	-DQCBOR_DISABLE_PREFERRED_FLOAT
	-DQCBOR_DISABLE_FLOAT_HW_USE
	-DQCBOR_DISABLE_INDEFINITE_LENGTH_STRINGS
)

checked=0
skipped=()
for f in "${SRCS[@]}"; do
	rel="${f#"$SRC_DIR"/}"
	case "$rel" in
	main.c | usb/* | board/user_presence.c | flash/flash_kv.c | crypto/crypto_hal.c)
		skipped+=("$rel")
		continue
		;;
	esac
	echo "check: $rel"
	"$CC" "${CFLAGS[@]}" "$f"
	checked=$((checked + 1))
done

if [[ $checked -eq 0 ]]; then
	echo "error: no host-portable sources checked" >&2
	exit 1
fi
if [[ ${#skipped[@]} -gt 0 ]]; then
	echo "check: skipped firmware-only sources (validated by make build): ${skipped[*]}"
fi
echo "Host syntax pass complete ($checked portable sources)"
