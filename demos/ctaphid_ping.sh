#!/usr/bin/env bash
# Milestone 1: CTAPHID INIT + PING against a flashed fdrp2040 (raw HID only).
#
# Pre-check (optional): fido2-token -L   # device should be listed
# Do NOT use fido2-token -I here — GetInfo arrives in a later milestone.
#
# Device selection:
#   FDRP2040_HID=/dev/hidrawN ./demos/ctaphid_ping.sh
#   or omit to auto-pick the first HID with FIDO Usage Page 0xF1D0.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

if [[ "${1:-}" == "-h" || "${1:-}" == "--help" ]]; then
	cat <<'EOF'
Usage: demos/ctaphid_ping.sh

Environment:
  FDRP2040_HID   Path to hidraw device (optional)

Sends CTAPHID_INIT and a multi-frame CTAPHID_PING; checks nonce echo and payload echo.
Does not call authenticatorGetInfo / fido2-token -I.
EOF
	exit 0
fi

export FDRP2040_HID="${FDRP2040_HID:-}"

exec python3 - <<'PY'
import os
import sys
import glob
import secrets

PACKET = 64
INIT_PAYLOAD = 57
CONT_PAYLOAD = 59
BROADCAST = 0xFFFFFFFF
CMD_INIT = 0x06
CMD_PING = 0x01
TYPE_INIT = 0x80


def be32(v: int) -> bytes:
    return bytes([(v >> 24) & 0xFF, (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF])


def read_be32(b: bytes, off: int = 0) -> int:
    return (b[off] << 24) | (b[off + 1] << 16) | (b[off + 2] << 8) | b[off + 3]


def build_init(cid: int, cmd: int, payload: bytes) -> bytes:
    bcnt = len(payload)
    pkt = bytearray(PACKET)
    pkt[0:4] = be32(cid)
    pkt[4] = TYPE_INIT | (cmd & 0x7F)
    pkt[5] = (bcnt >> 8) & 0xFF
    pkt[6] = bcnt & 0xFF
    n = min(bcnt, INIT_PAYLOAD)
    pkt[7 : 7 + n] = payload[:n]
    return bytes(pkt)


def build_cont(cid: int, seq: int, chunk: bytes) -> bytes:
    pkt = bytearray(PACKET)
    pkt[0:4] = be32(cid)
    pkt[4] = seq & 0x7F
    n = min(len(chunk), CONT_PAYLOAD)
    pkt[5 : 5 + n] = chunk[:n]
    return bytes(pkt)


def fragment(cid: int, cmd: int, msg: bytes):
    frames = [build_init(cid, cmd, msg)]
    offset = min(len(msg), INIT_PAYLOAD)
    seq = 0
    while offset < len(msg):
        chunk = msg[offset : offset + CONT_PAYLOAD]
        frames.append(build_cont(cid, seq, chunk))
        offset += len(chunk)
        seq += 1
    return frames


def parse_init(pkt: bytes):
    if len(pkt) < PACKET:
        raise RuntimeError(f"short read: {len(pkt)}")
    if (pkt[4] & TYPE_INIT) == 0:
        raise RuntimeError("expected INIT frame")
    cid = read_be32(pkt, 0)
    cmd = pkt[4] & 0x7F
    bcnt = (pkt[5] << 8) | pkt[6]
    return cid, cmd, bcnt, pkt[7:]


def has_fido_usage_page(hidraw: str) -> bool:
    # /dev/hidrawN -> /sys/class/hidraw/hidrawN/device/report_descriptor
    name = os.path.basename(hidraw)
    path = f"/sys/class/hidraw/{name}/device/report_descriptor"
    try:
        data = open(path, "rb").read()
    except OSError:
        return False
    # Usage Page (FIDO Alliance) 0xF1D0 -> 06 D0 F1
    return b"\x06\xd0\xf1" in data


def find_device() -> str:
    env = os.environ.get("FDRP2040_HID", "").strip()
    if env:
        return env
    for path in sorted(glob.glob("/dev/hidraw*")):
        if has_fido_usage_page(path):
            return path
    raise SystemExit(
        "no FIDO HID device found (Usage Page 0xF1D0).\n"
        "Set FDRP2040_HID=/dev/hidrawN or flash the board and re-plug USB.\n"
        "Optional pre-check: fido2-token -L"
    )


def read_message(fd, expect_cid: int, expect_cmd: int, expect_bcnt: int) -> bytes:
    first = os.read(fd, PACKET)
    cid, cmd, bcnt, payload = parse_init(first)
    if cid != expect_cid:
        raise RuntimeError(f"CID mismatch: got {cid:#x} want {expect_cid:#x}")
    if cmd != expect_cmd:
        raise RuntimeError(f"CMD mismatch: got {cmd:#x} want {expect_cmd:#x}")
    if bcnt != expect_bcnt:
        raise RuntimeError(f"bcnt mismatch: got {bcnt} want {expect_bcnt}")
    out = bytearray(payload[: min(bcnt, INIT_PAYLOAD)])
    seq = 0
    while len(out) < bcnt:
        cont = os.read(fd, PACKET)
        if len(cont) < PACKET:
            raise RuntimeError("short CONT read")
        if read_be32(cont, 0) != expect_cid:
            raise RuntimeError("CONT CID mismatch")
        if cont[4] != seq:
            raise RuntimeError(f"CONT seq mismatch: got {cont[4]} want {seq}")
        need = bcnt - len(out)
        out.extend(cont[5 : 5 + min(need, CONT_PAYLOAD)])
        seq += 1
    return bytes(out)


def hid_write(fd, frame: bytes) -> None:
    # Linux hidraw expects the report ID byte (0x00 for this unnumbered report)
    # followed by the 64-byte CTAPHID frame.
    os.write(fd, b"\x00" + frame)


def main() -> int:
    path = find_device()
    print(f"using {path}")
    fd = os.open(path, os.O_RDWR)

    try:
        nonce = secrets.token_bytes(8)
        hid_write(fd, build_init(BROADCAST, CMD_INIT, nonce))
        resp = read_message(fd, BROADCAST, CMD_INIT, 17)
        if resp[:8] != nonce:
            raise RuntimeError("INIT nonce echo mismatch")
        cid = read_be32(resp, 8)
        if cid == 0 or cid == BROADCAST:
            raise RuntimeError(f"invalid allocated CID {cid:#x}")
        print(f"INIT ok; allocated CID={cid:#010x}")

        # Multi-frame PING: > 57 bytes so CONT is required.
        payload = bytes((0xA0 + (i & 0x1F)) for i in range(INIT_PAYLOAD + 20))
        for frame in fragment(cid, CMD_PING, payload):
            hid_write(fd, frame)
        echo = read_message(fd, cid, CMD_PING, len(payload))
        if echo != payload:
            raise RuntimeError("PING echo mismatch")
        print(f"PING ok; echoed {len(payload)} bytes (multi-frame)")
        print("Milestone 1 CTAPHID INIT+PING passed")
        return 0
    finally:
        os.close(fd)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(f"error: {exc}", file=sys.stderr)
        sys.exit(1)
PY
