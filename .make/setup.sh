#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/../fdrp2040" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
LIB_DIR="$ROOT_DIR/lib"
THIRD_PARTY_DIR="$REPO_ROOT/third_party"
SDK_DIR="$THIRD_PARTY_DIR/pico-sdk"
QCBOR_DIR="$THIRD_PARTY_DIR/qcbor"
MICRO_ECC_DIR="$THIRD_PARTY_DIR/micro-ecc"
IMPORT_CMAKE="$REPO_ROOT/pico_sdk_import.cmake"

CATCH_URL="https://github.com/catchorg/Catch2/releases/download/v2.13.10/catch.hpp"
QCBOR_TAG="${QCBOR_TAG:-v1.7.1}"
QCBOR_URL="https://github.com/laurencelundblade/QCBOR/archive/refs/tags/${QCBOR_TAG}.tar.gz"
MICRO_ECC_COMMIT="${MICRO_ECC_COMMIT:-13d27b5c093ff99246b87bad0b4e496afcd5fa41}"
MICRO_ECC_URL="https://github.com/kmackay/micro-ecc/archive/${MICRO_ECC_COMMIT}.tar.gz"
PICO_SDK_TAG="${PICO_SDK_TAG:-2.1.1}"
PICO_SDK_URL="https://github.com/raspberrypi/pico-sdk.git"

download_file() {
	local url="$1"
	local dest="$2"
	if command -v curl >/dev/null 2>&1; then
		curl -fsSL "$url" -o "$dest"
	elif command -v wget >/dev/null 2>&1; then
		wget -qO "$dest" "$url"
	else
		echo "error: need curl or wget to download dependencies" >&2
		return 1
	fi
}

extract_tarball() {
	local url="$1"
	local dest="$2"
	local tmp
	tmp="$(mktemp -d)"
	if ! download_file "$url" "$tmp/src.tar.gz"; then
		rm -rf "$tmp"
		return 1
	fi
	rm -rf "$dest"
	mkdir -p "$dest"
	if ! tar -xzf "$tmp/src.tar.gz" -C "$dest" --strip-components=1; then
		rm -rf "$tmp" "$dest"
		return 1
	fi
	rm -rf "$tmp"
}

mkdir -p "$LIB_DIR" "$THIRD_PARTY_DIR"

if [[ -f "$LIB_DIR/catch.hpp" ]]; then
	echo "Catch2 header already present: $LIB_DIR/catch.hpp"
else
	echo "Downloading Catch2 header..."
	download_file "$CATCH_URL" "$LIB_DIR/catch.hpp"
	echo "Done: $LIB_DIR/catch.hpp"
fi

if [[ -f "$QCBOR_DIR/src/qcbor_decode.c" ]]; then
	echo "QCBOR already present: $QCBOR_DIR"
else
	echo "Fetching QCBOR $QCBOR_TAG into $QCBOR_DIR (git-ignored)..."
	extract_tarball "$QCBOR_URL" "$QCBOR_DIR"
	echo "Done: $QCBOR_DIR"
fi

if [[ -f "$MICRO_ECC_DIR/uECC.c" ]]; then
	echo "micro-ecc already present: $MICRO_ECC_DIR"
else
	echo "Fetching micro-ecc $MICRO_ECC_COMMIT into $MICRO_ECC_DIR (git-ignored)..."
	extract_tarball "$MICRO_ECC_URL" "$MICRO_ECC_DIR"
	echo "Done: $MICRO_ECC_DIR"
fi

SDK_PATH=""
if [[ -f "$SDK_DIR/pico_sdk_init.cmake" ]]; then
	SDK_PATH="$SDK_DIR"
	echo "Pico SDK already present: $SDK_DIR"
elif [[ -n "${PICO_SDK_PATH:-}" && -f "${PICO_SDK_PATH}/pico_sdk_init.cmake" ]]; then
	SDK_PATH="$PICO_SDK_PATH"
	echo "Using PICO_SDK_PATH: $PICO_SDK_PATH"
else
	if [[ -n "${PICO_SDK_PATH:-}" ]]; then
		echo "error: PICO_SDK_PATH is set but invalid: $PICO_SDK_PATH" >&2
		exit 1
	fi
	if ! command -v git >/dev/null 2>&1; then
		echo "error: need git to clone the Pico SDK" >&2
		exit 1
	fi
	echo "Cloning Pico SDK $PICO_SDK_TAG into $SDK_DIR (git-ignored)..."
	git clone --depth 1 --branch "$PICO_SDK_TAG" \
		--recurse-submodules --shallow-submodules \
		"$PICO_SDK_URL" "$SDK_DIR"
	SDK_PATH="$SDK_DIR"
	echo "Done: $SDK_DIR"
fi

IMPORT_SRC="$SDK_PATH/external/pico_sdk_import.cmake"
if [[ -f "$IMPORT_SRC" ]]; then
	cp -f "$IMPORT_SRC" "$IMPORT_CMAKE"
	echo "Updated: $IMPORT_CMAKE"
else
	echo "warning: $IMPORT_SRC not found; keeping existing $IMPORT_CMAKE if present" >&2
fi
