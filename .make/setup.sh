#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/../fdrp2040" && pwd)"
LIB_DIR="$ROOT_DIR/lib"
CATCH_URL="https://github.com/catchorg/Catch2/releases/download/v2.13.10/catch.hpp"

mkdir -p "$LIB_DIR"
if [[ -f "$LIB_DIR/catch.hpp" ]]; then
	echo "Catch2 header already present: $LIB_DIR/catch.hpp"
	exit 0
fi

echo "Downloading Catch2 header..."
if command -v curl >/dev/null 2>&1; then
	curl -fsSL "$CATCH_URL" -o "$LIB_DIR/catch.hpp"
elif command -v wget >/dev/null 2>&1; then
	wget -qO "$LIB_DIR/catch.hpp" "$CATCH_URL"
else
	echo "error: need curl or wget to download Catch2" >&2
	exit 1
fi
echo "Done: $LIB_DIR/catch.hpp"
