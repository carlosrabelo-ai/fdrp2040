#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BINARY_NAME="${BINARY_NAME:-fdrp2040}"

cd "$REPO_ROOT"
rm -rf build dist
rm -rf bin/host-obj
rm -f "bin/${BINARY_NAME}" "bin/${BINARY_NAME}.uf2" "bin/${BINARY_NAME}.elf" "bin/${BINARY_NAME}-tests"
echo "Cleaned build/, dist/, and bin artifacts (kept bin/.gitkeep)"
