#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/../fdrp2040" && pwd)"
REPO_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SRC_DIR="$ROOT_DIR/src"
TEST_DIR="$ROOT_DIR/tests"
LIB_DIR="$ROOT_DIR/lib"
BUILD_DIR="$REPO_ROOT/bin"
OBJ_DIR="$BUILD_DIR/host-obj"
BINARY_NAME="${BINARY_NAME:-fdrp2040}"
CC="${CC:-gcc}"
CXX="${CXX:-g++}"
CXXFLAGS="-std=c++20 -Wall -Wextra -Wpedantic -I$LIB_DIR -I$SRC_DIR"
CFLAGS="-std=c11 -Wall -Wextra -Wpedantic -I$SRC_DIR"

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
		echo "$SRC_DIR/crypto/crypto_hal.c"
	} | LC_ALL=C sort
)

PICO_SDK_PATH="${PICO_SDK_PATH:-}"
if [[ -z "$PICO_SDK_PATH" || ! -d "$PICO_SDK_PATH/lib/mbedtls" ]]; then
	echo "error: PICO_SDK_PATH must point to a Pico SDK with lib/mbedtls" >&2
	exit 1
fi
MBEDTLS_DIR="$PICO_SDK_PATH/lib/mbedtls"
MBEDTLS_CFLAGS=(
	"-I$MBEDTLS_DIR/include"
	"-DMBEDTLS_CONFIG_FILE=\"crypto/mbedtls_config_host.h\""
)
MBEDTLS_SRCS=(
	"$MBEDTLS_DIR/library/aes.c"
	"$MBEDTLS_DIR/library/sha256.c"
	"$MBEDTLS_DIR/library/md.c"
	"$MBEDTLS_DIR/library/platform_util.c"
	"$MBEDTLS_DIR/library/platform.c"
)

mkdir -p "$BUILD_DIR" "$OBJ_DIR"
OBJS=()

for src in "${HOST_C_SRCS[@]}" "${MBEDTLS_SRCS[@]}"; do
	base="$(basename "$src" .c)"
	obj="$OBJ_DIR/${base}.o"
	$CC $CFLAGS "${MBEDTLS_CFLAGS[@]}" -c "$src" -o "$obj"
	OBJS+=("$obj")
done

$CXX $CXXFLAGS "${MBEDTLS_CFLAGS[@]}" "${TEST_SRCS[@]}" "${OBJS[@]}" \
	-o "$BUILD_DIR/${BINARY_NAME}-tests"
echo "Running tests..."
exec "$BUILD_DIR/${BINARY_NAME}-tests" "$@"
