#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/../fdrp2040" && pwd)"
REPO_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SRC_DIR="$ROOT_DIR/src"
QCBOR_DIR="$REPO_ROOT/third_party/qcbor"
MICRO_ECC_DIR="$REPO_ROOT/third_party/micro-ecc"

if ! command -v cppcheck >/dev/null 2>&1; then
	echo "cppcheck not installed; skipping lint"
	exit 0
fi

cppcheck --enable=warning,style,performance --std=c11 \
	--error-exitcode=1 \
	--suppress=missingIncludeSystem \
	-I "$SRC_DIR" -I "$SRC_DIR/usb" \
	-I "$QCBOR_DIR/inc" -I "$QCBOR_DIR/src" \
	-I "$MICRO_ECC_DIR" \
	-DUSEFULBUF_DISABLE_ALL_FLOAT \
	-DQCBOR_DISABLE_PREFERRED_FLOAT \
	-DQCBOR_DISABLE_FLOAT_HW_USE \
	-DQCBOR_DISABLE_INDEFINITE_LENGTH_STRINGS \
	-DuECC_SUPPORTS_secp256r1=1 \
	"$SRC_DIR"
