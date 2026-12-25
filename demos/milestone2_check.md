# Milestone 2 check

Confirm flash persistence (boot self-test), user-presence LED wink, and that host crypto vectors already pass under `make test`. No CDC serial console is required.

Crypto correctness for CTAP2 is locked by host vectors in this milestone; full authenticator flows come later.

## 1. Build and flash

```bash
export PICO_SDK_PATH=/path/to/pico-sdk
make quality   # or: make test && make build
make flash UF2_MOUNT=/media/$USER/RPI-RP2
```

See `demos/usb_enum.md` for alternate flash steps and `lsusb` / `fido2-token -L` enumeration checks.

## 2. Boot self-test (LED)

After the board resets from the UF2 copy:

1. Watch the onboard LED.
2. **Pass:** two short blinks, then idle (LED off).
3. **Fail:** continuous slow blink (~1 Hz) until reset — do not continue; rebuild/reflash and check flash wiring.

Power-cycle once more and confirm the double-blink still appears (flash KV + RNG path survives reboot).

## 3. CTAPHID WINK (LED)

With the device enumerated as FIDO HID:

1. Optional pre-check: `fido2-token -L` lists the key.
2. Run INIT+PING (Milestone 1):

   ```bash
   ./demos/ctaphid_ping.sh
   ```

3. Send `CTAPHID_WINK` on the allocated channel and confirm the LED blinks (`up_wink`). Example one-shot (after a successful INIT in a Python session, or extend `ctaphid_ping.sh`):

   ```bash
   # Uses the same device discovery as demos/ctaphid_ping.sh
   FDRP2040_HID=/dev/hidrawN python3 - <<'PY'
   import os, glob, secrets
   PACKET, BROADCAST, TYPE_INIT = 64, 0xFFFFFFFF, 0x80
   CMD_INIT, CMD_WINK = 0x06, 0x08

   def be32(v):
       return bytes([(v >> 24) & 0xFF, (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF])

   def build_init(cid, cmd, payload=b""):
       pkt = bytearray(PACKET)
       pkt[0:4] = be32(cid)
       pkt[4] = TYPE_INIT | (cmd & 0x7F)
       pkt[5] = (len(payload) >> 8) & 0xFF
       pkt[6] = len(payload) & 0xFF
       pkt[7:7 + len(payload)] = payload
       return bytes(pkt)

   def find_dev():
       env = os.environ.get("FDRP2040_HID", "").strip()
       if env:
           return env
       for path in sorted(glob.glob("/dev/hidraw*")):
           name = os.path.basename(path)
           rd = f"/sys/class/hidraw/{name}/device/report_descriptor"
           try:
               if b"\x06\xd0\xf1" in open(rd, "rb").read():
                   return path
           except OSError:
               pass
       raise SystemExit("no FIDO HID device found")

   path = find_dev()
   fd = os.open(path, os.O_RDWR)
   nonce = secrets.token_bytes(8)
   os.write(fd, b"\x00" + build_init(BROADCAST, CMD_INIT, nonce))
   resp = os.read(fd, PACKET)
   cid = int.from_bytes(resp[15:19], "big")
   os.write(fd, b"\x00" + build_init(cid, CMD_WINK, b""))
   _ = os.read(fd, PACKET)
   os.close(fd)
   print(f"WINK sent on {path} cid={cid:#010x}; watch the LED")
   PY
   ```

Watch for a short LED blink pattern from `up_wink` (about 250 ms of toggles).

## 4. Host crypto (no hardware)

Already covered by `make test` / `make quality`:

- `test_flash_kv_crc32`
- `test_crypto_sha256_vectors`
- `test_crypto_hmac_sha256_vectors`
- `test_crypto_aes256_cbc_roundtrip`
- `test_crypto_p256_sign_verify`

## Explicit non-goals

- `fido2-token -I` / GetInfo — Milestone 3 (`005`).
- ClientPIN, resident keys, Reset — Milestone 4 (`006`).
