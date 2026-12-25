#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"

run_step() {
	local label="$1"
	shift
	echo "quality: running $label"
	"$@" || {
		echo "quality: FAILED at $label" >&2
		exit 1
	}
}

run_step fmt "$SCRIPT_DIR/fmt.sh"
run_step lint "$SCRIPT_DIR/lint.sh"
run_step test "$SCRIPT_DIR/test.sh"
run_step build "$SCRIPT_DIR/build.sh"
echo "quality: ok"
