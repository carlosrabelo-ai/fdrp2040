# USB enumeration check

Confirm that a flashed `fdrp2040` board appears as a FIDO HID device.

## Build and flash

1. Set the Pico SDK path and build:

   ```bash
   export PICO_SDK_PATH=/path/to/pico-sdk
   make build
   ```

2. Hold the board `BOOTSEL` button, plug USB, then copy the UF2 with either helper:

   ```bash
   make flash UF2_MOUNT=/media/$USER/RPI-RP2
   # or:
   make run -- /media/$USER/RPI-RP2
   # or manually:
   cp bin/fdrp2040.uf2 /media/$USER/RPI-RP2/
   ```

   Without a mount path, `make flash` prints usage and exits 0 (safe when no board is attached).

3. The board resets and should re-enumerate as a normal USB device (not `RPI-RP2`).

## Check with lsusb

```bash
lsusb | grep -i 1209
```

Expected default VID:PID is `1209:0001` (override with CMake `FDRP2040_USB_VID` / `FDRP2040_USB_PID` if you changed them).

For more detail:

```bash
lsusb -d 1209:0001 -v 2>/dev/null | grep -E 'idVendor|idProduct|iProduct|iSerial|bInterfaceClass'
```

Expect product string `fdrp2040 FIDO2 Key` and a non-empty serial (board unique ID hex).

## Check with libfido2

If `fido2-token` is installed:

```bash
fido2-token -L
```

The device should be listed. Do **not** require `fido2-token -I` yet — that needs CTAP2 GetInfo, which is not part of this foundation checkpoint.
