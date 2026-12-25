#!/usr/bin/env bash
set -euo pipefail

BINARY_NAME="${BINARY_NAME:-fdrp2040}"

user_home() {
	if [ "$(id -u)" -eq 0 ] && [ -n "${SUDO_USER:-}" ] && [ "$SUDO_USER" != "root" ]; then
		getent passwd "$SUDO_USER" | cut -d: -f6
		return
	fi
	echo "${HOME}"
}

UH="$(user_home)"
if [ -n "${PREFIX:-}" ]; then
	INSTALL_PREFIX="${PREFIX%/}"
else
	INSTALL_PREFIX="$UH/.local"
fi

targets=(
	"$INSTALL_PREFIX/bin/$BINARY_NAME"
	"$INSTALL_PREFIX/share/$BINARY_NAME/${BINARY_NAME}.uf2"
)

removed=0
for target in "${targets[@]}"; do
	if [ ! -e "$target" ]; then
		continue
	fi
	dir="$(dirname "$target")"
	if [ -w "$dir" ] 2>/dev/null && rm -f "$target" 2>/dev/null; then
		:
	else
		sudo rm -f "$target"
	fi
	echo "Removed: $target"
	removed=$((removed + 1))
done

if [ "$removed" -eq 0 ]; then
	echo "Not installed (checked: ${targets[*]})"
fi
