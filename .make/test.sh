#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/../fdrp2040" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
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
	"$SCRIPT_DIR/setup.sh"
fi

mapfile -t TEST_SRCS < <(find "$TEST_DIR" -maxdepth 1 -name '*.cpp' -print | LC_ALL=C sort)
if [[ ${#TEST_SRCS[@]} -eq 0 ]]; then
	echo "error: no tests under $TEST_DIR" >&2
	exit 1
fi

mapfile -t HOST_C_SRCS < <(
	{
		find "$SRC_DIR/ctaphid" -maxdepth 1 -name '*.c' -print
		# flash_kv.c is Pico/XIP-only; host tests use an in-memory fake + CRC helpers.
		find "$SRC_DIR/flash" -maxdepth 1 -name 'crc32.c' -print
		echo "$SRC_DIR/crypto/crypto_hal.c"
		find "$SRC_DIR/ctap2" -maxdepth 1 -name '*.c' -print
		find "$SRC_DIR/cred" -maxdepth 1 -name '*.c' -print
		echo "$TEST_DIR/flash_kv_fake.c"
		echo "$TEST_DIR/user_presence_fake.c"
	} | LC_ALL=C sort
)

source "$SCRIPT_DIR/pico_sdk.sh"
resolve_pico_sdk_path "$REPO_ROOT"
MBEDTLS_DIR="$PICO_SDK_PATH/lib/mbedtls"
MICRO_ECC_DIR="$REPO_ROOT/third_party/micro-ecc"
QCBOR_DIR="$REPO_ROOT/third_party/qcbor"
if [[ ! -f "$QCBOR_DIR/src/qcbor_decode.c" || ! -f "$MICRO_ECC_DIR/uECC.c" ]]; then
	echo "error: local third-party dependencies are missing" >&2
	echo "hint:  run make setup" >&2
	exit 1
fi
MBEDTLS_CFLAGS=(
	"-I$MBEDTLS_DIR/include"
	"-DMBEDTLS_CONFIG_FILE=\"crypto/mbedtls_config_host.h\""
)
UECC_CFLAGS=(
	"-I$MICRO_ECC_DIR"
	"-DuECC_OPTIMIZATION_LEVEL=2"
	"-DuECC_SUPPORTS_secp160r1=0"
	"-DuECC_SUPPORTS_secp192r1=0"
	"-DuECC_SUPPORTS_secp224r1=0"
	"-DuECC_SUPPORTS_secp256r1=1"
	"-DuECC_SUPPORTS_secp256k1=0"
	"-DuECC_SUPPORT_COMPRESSED_POINT=0"
)
QCBOR_CFLAGS=(
	"-I$QCBOR_DIR/inc"
	"-I$QCBOR_DIR/src"
	"-DUSEFULBUF_DISABLE_ALL_FLOAT"
	"-DQCBOR_DISABLE_PREFERRED_FLOAT"
	"-DQCBOR_DISABLE_FLOAT_HW_USE"
	"-DQCBOR_DISABLE_INDEFINITE_LENGTH_STRINGS"
)
MBEDTLS_SRCS=(
	"$MBEDTLS_DIR/library/aes.c"
	"$MBEDTLS_DIR/library/sha256.c"
	"$MBEDTLS_DIR/library/md.c"
	"$MBEDTLS_DIR/library/platform_util.c"
	"$MBEDTLS_DIR/library/platform.c"
)
UECC_SRCS=("$MICRO_ECC_DIR/uECC.c")
QCBOR_SRCS=(
	"$QCBOR_DIR/src/UsefulBuf.c"
	"$QCBOR_DIR/src/qcbor_encode.c"
	"$QCBOR_DIR/src/qcbor_decode.c"
	"$QCBOR_DIR/src/qcbor_err_to_str.c"
	"$QCBOR_DIR/src/ieee754.c"
)

mkdir -p "$BUILD_DIR" "$OBJ_DIR"
OBJS=()

for src in "${HOST_C_SRCS[@]}" "${MBEDTLS_SRCS[@]}" "${UECC_SRCS[@]}" "${QCBOR_SRCS[@]}"; do
	base="$(basename "$src" .c)"
	obj="$OBJ_DIR/${base}.o"
	extra=()
	if [[ "$src" == *"/micro-ecc/"* || "$src" == *"/crypto/crypto_hal.c" || "$src" == *"/cred/"* ]]; then
		extra=("${UECC_CFLAGS[@]}")
	fi
	if [[ "$src" == *"/qcbor/"* || "$src" == *"/ctap2/"* ]]; then
		extra+=("${QCBOR_CFLAGS[@]}")
	fi
	$CC $CFLAGS "${MBEDTLS_CFLAGS[@]}" "${extra[@]}" -c "$src" -o "$obj"
	OBJS+=("$obj")
done

$CXX $CXXFLAGS "${MBEDTLS_CFLAGS[@]}" "${UECC_CFLAGS[@]}" "${QCBOR_CFLAGS[@]}" \
	"${TEST_SRCS[@]}" "${OBJS[@]}" \
	-o "$BUILD_DIR/${BINARY_NAME}-tests"
echo "Running tests..."
exec "$BUILD_DIR/${BINARY_NAME}-tests" "$@"
