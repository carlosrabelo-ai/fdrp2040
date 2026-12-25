#!/usr/bin/env bash
set -euo pipefail

BINARY_NAME="${BINARY_NAME:-fdrp2040}"
PACKAGE_NAME="${PACKAGE_NAME:-$BINARY_NAME}"
ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
SRC="$ROOT_DIR/bin/$BINARY_NAME"
UF2="$ROOT_DIR/bin/${BINARY_NAME}.uf2"
DIST_DIR="$ROOT_DIR/dist"
STAGE="$DIST_DIR/deb-root"

git_version() {
	git -C "$ROOT_DIR" describe --tags --always --dirty 2>/dev/null || echo 0.0.0
}

if [ -n "${VERSION:-}" ]; then
	VERSION="${VERSION#v}"
	if [[ ! "$VERSION" =~ ^[0-9] ]]; then
		echo "error: VERSION must start with a digit (Debian policy): $VERSION" >&2
		exit 1
	fi
else
	RAW="$(git_version)"
	RAW="${RAW#v}"
	if [[ "$RAW" =~ ^[0-9] ]]; then
		VERSION="$RAW"
	else
		RAW="${RAW:-g0}"
		VERSION="0.0.0+${RAW//-/.}"
	fi
fi

ARCH="$(dpkg --print-architecture 2>/dev/null || echo amd64)"
MAINTAINER="${MAINTAINER:-$(git -C "$ROOT_DIR" config user.email 2>/dev/null || echo unknown@localhost)}"
MAINTAINER_NAME="${MAINTAINER_NAME:-$(git -C "$ROOT_DIR" config user.name 2>/dev/null || echo Unknown)}"
DESCRIPTION="${DESCRIPTION:-fdrp2040 FIDO2 RP2040 firmware flash helper}"

if [ ! -x "$SRC" ]; then
	echo "error: missing binary: $SRC" >&2
	echo "hint:  run make build first" >&2
	exit 1
fi

if [ ! -f "$UF2" ]; then
	echo "error: missing UF2: $UF2" >&2
	echo "hint:  run make build first" >&2
	exit 1
fi

if ! command -v dpkg-deb >/dev/null 2>&1; then
	echo "error: dpkg-deb not found (install dpkg)" >&2
	exit 1
fi

rm -rf "$STAGE"
trap 'rm -rf "$STAGE"' EXIT
install -D -m 755 "$SRC" "$STAGE/usr/bin/$BINARY_NAME"
install -D -m 644 "$UF2" "$STAGE/usr/share/$PACKAGE_NAME/${BINARY_NAME}.uf2"
mkdir -p "$STAGE/DEBIAN"

cat >"$STAGE/DEBIAN/control" <<EOF
Package: ${PACKAGE_NAME}
Version: ${VERSION}
Section: utils
Priority: optional
Architecture: ${ARCH}
Maintainer: ${MAINTAINER_NAME} <${MAINTAINER}>
Description: ${DESCRIPTION}
EOF

OUT="${DIST_DIR}/${PACKAGE_NAME}_${VERSION}_${ARCH}.deb"
mkdir -p "$DIST_DIR"
dpkg-deb --root-owner-group --build "$STAGE" "$OUT"
rm -rf "$STAGE"

echo "Package ready: $OUT"
echo "Install with: sudo dpkg -i $OUT"
