#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

rm -rf build
rm -f bin/fdrp2040.uf2 bin/fdrp2040.elf
echo "Cleaned build/ and bin firmware artifacts"
