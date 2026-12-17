#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/../fdrp2040" && pwd)"
REPO_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SRC_DIR="$ROOT_DIR/src"
TEST_DIR="$ROOT_DIR/tests"
LIB_DIR="$ROOT_DIR/lib"
BUILD_DIR="$REPO_ROOT/bin"
BINARY_NAME="${BINARY_NAME:-fdrp2040}"
CXX="${CXX:-g++}"
CXXFLAGS="-std=c++20 -Wall -Wextra -Wpedantic -I$LIB_DIR -I$SRC_DIR"

if [[ ! -f "$LIB_DIR/catch.hpp" ]]; then
	echo "Catch2 missing; running setup..." >&2
	"$(dirname "$0")/setup.sh"
fi

mapfile -t TEST_SRCS < <(find "$TEST_DIR" -maxdepth 1 -name '*.cpp' -print | LC_ALL=C sort)
if [[ ${#TEST_SRCS[@]} -eq 0 ]]; then
	echo "error: no tests under $TEST_DIR" >&2
	exit 1
fi

mapfile -t HOST_C_SRCS < <(
	{
		find "$SRC_DIR/ctaphid" -maxdepth 1 -name '*.c' -print
		# flash_kv.c is Pico/XIP-only; host tests link CRC helpers only.
		find "$SRC_DIR/flash" -maxdepth 1 -name 'crc32.c' -print
	} | LC_ALL=C sort
)

mkdir -p "$BUILD_DIR"
$CXX $CXXFLAGS "${TEST_SRCS[@]}" "${HOST_C_SRCS[@]}" -o "$BUILD_DIR/${BINARY_NAME}-tests"
echo "Running tests..."
exec "$BUILD_DIR/${BINARY_NAME}-tests" "$@"
