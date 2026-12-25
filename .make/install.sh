#!/usr/bin/env bash
set -euo pipefail

BINARY_NAME="${BINARY_NAME:-fdrp2040}"
ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
SRC="$ROOT_DIR/bin/$BINARY_NAME"
UF2_SRC="$ROOT_DIR/bin/${BINARY_NAME}.uf2"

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

INSTALL_DIR="$INSTALL_PREFIX/bin"
SHARE_DIR="$INSTALL_PREFIX/share/$BINARY_NAME"
DEST="$INSTALL_DIR/$BINARY_NAME"
UF2_DEST="$SHARE_DIR/${BINARY_NAME}.uf2"

if [ ! -x "$SRC" ]; then
	echo "error: missing binary: $SRC" >&2
	echo "hint:  run make build first" >&2
	exit 1
fi

if [ ! -f "$UF2_SRC" ]; then
	echo "error: missing UF2: $UF2_SRC" >&2
	echo "hint:  run make build first" >&2
	exit 1
fi

can_write_dir() {
	local dir="$1"
	while [ ! -e "$dir" ]; do
		dir="$(dirname "$dir")"
	done
	[ -w "$dir" ]
}

NEED_SUDO=0
AS_SUDO_USER=0
if [ "$(id -u)" -eq 0 ] && [ -n "${SUDO_USER:-}" ] && [ "$SUDO_USER" != "root" ]; then
	case "$INSTALL_DIR" in
	"$UH" | "$UH"/*)
		NEED_SUDO=1
		AS_SUDO_USER=1
		;;
	esac
elif ! can_write_dir "$INSTALL_DIR" || ! can_write_dir "$SHARE_DIR"; then
	NEED_SUDO=1
fi

install_file() {
	local mode="$1"
	local src="$2"
	local dest="$3"
	if [ "$NEED_SUDO" -eq 1 ]; then
		if [ "$AS_SUDO_USER" -eq 1 ]; then
			sudo -u "$SUDO_USER" install -D -m "$mode" "$src" "$dest"
		else
			sudo install -D -m "$mode" "$src" "$dest"
		fi
	else
		install -D -m "$mode" "$src" "$dest"
	fi
}

install_file 755 "$SRC" "$DEST"
install_file 644 "$UF2_SRC" "$UF2_DEST"

echo "Installed: $DEST"
echo "Installed: $UF2_DEST"
