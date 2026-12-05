# 3. Backing up the stock firmware

Always keep a full flash backup before writing anything: it is the only way back to HomeWhiz.

> **Your backup is private.** The flash contains your home Wi-Fi password (NVS) and the module's
> HomeWhiz cloud device certificate (`/cert.sec` in the SPIFFS `storage` partition). Never upload or share it.

## What you need

- A USB-TTL adapter that can run at **3.3 V** (FT232RL boards with a 3V3/5V jumper work well; CH340 and
  PL2303 also work). Never put 5 V on the module's 3V3 pad.
- Pogo pins / a probe jig / Dupont pins for the 6-pad header ([pin map](01-hardware.md#6-pad-programming-header)).
- Python with `pip install esptool` (esptool 5.x syntax shown).

## Wiring

![Flash wiring](images/wiring-flash.svg)

| USB-TTL | Pad |
|---|---|
| GND | GND (top left) |
| 3V3 | 3V3 (bottom left) |
| RXD | TXD0 (bottom middle) |
| TXD | RXD0 (bottom right) |
| (bridge) | IO0 (top middle) to GND while powering up |

J1 (the AC cable) stays **unplugged**.

**Power options:**
- From the adapter's 3V3 pin: fine for reading and writing flash. Many adapters cannot supply the current
  spike when Wi-Fi starts, so the module may brown out and reboot once the firmware runs. That is normal;
  it runs fine in the AC.
- Or feed 12 V into J1 red (+) / black (-) from a bench supply and leave the 3V3 pad unconnected.
  The adapter GND must still go to the GND pad. Never use both supplies at once.

Most cheap adapters have no DTR/RTS auto-reset wired, so use `--before no-reset` and enter download mode by hand:
bridge IO0 to GND, **then** plug in the USB adapter (or apply power). Replug to reset between commands.

## Commands

```
esptool --port COM3 --before no-reset chip-id
espefuse --port COM3 --before no-reset summary
```

Check the eFuse summary before reading:
- `FLASH_CRYPT_CNT` must be **0** (an odd number of set bits = flash encryption on).
- `ABS_DONE_0` / `ABS_DONE_1` must be **False** (secure boot off).

If either is set, stop: a dump would be encrypted and ESPHome could not be flashed the normal way.
On our modules `DISABLE_APP_CPU = True` (single-core SOLO chip) and both checks were clean.

Read the whole 4 MB flash, twice, and compare:

```
esptool --port COM3 --before no-reset --after no-reset -b 460800 read-flash 0 ALL module-flash-1.bin
(replug with IO0 bridged)
esptool --port COM3 --before no-reset --after no-reset -b 460800 read-flash 0 ALL module-flash-2.bin
```

Compare hashes (`Get-FileHash` on Windows, `sha256sum` on Linux/macOS). They must match. If 460800 baud is
unreliable on your adapter, use `-b 115200`. After a high-speed read the flasher stub stays at that speed, so
replug before the next command.

## Partition layout (stock)

| Name | Type | Offset | Size |
|---|---|---|---|
| nvs | data/nvs | 0x9000 | 16 KB |
| otadata | data/ota | 0xD000 | 8 KB |
| ota_0 | app | 0x10000 | 1400 KB |
| ota_1 | app | 0x170000 | 1400 KB |
| storage | data (SPIFFS) | 0x2CE000 | 1 MB |

## Restore

```
esptool --port COM3 --before no-reset -b 460800 write-flash 0 module-flash-1.bin
```
