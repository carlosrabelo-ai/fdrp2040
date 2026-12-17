#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"

"$SCRIPT_DIR/fmt.sh"
"$SCRIPT_DIR/lint.sh"
"$SCRIPT_DIR/test.sh"
"$SCRIPT_DIR/build.sh"
echo "quality: ok"
