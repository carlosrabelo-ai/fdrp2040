#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/../fdrp2040" && pwd)"
SRC_DIR="$ROOT_DIR/src"
TEST_DIR="$ROOT_DIR/tests"

if ! command -v clang-format >/dev/null 2>&1; then
	echo "clang-format not installed; skipping fmt"
	exit 0
fi

find "$SRC_DIR" "$TEST_DIR" \( -name '*.c' -o -name '*.h' -o -name '*.cpp' -o -name '*.hpp' \) -print0 \
	| xargs -0 -r clang-format -i
echo "Formatted sources under fdrp2040/src and fdrp2040/tests"
