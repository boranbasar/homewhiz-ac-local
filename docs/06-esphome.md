# 6. ESPHome: build, flash, install

## Build

1. Install ESPHome (2025.11 or newer; tested with 2026.11.2):
   `pip install esphome`, or use the ESPHome Device Builder add-on in Home Assistant.
2. Copy the [`esphome/`](../esphome/) folder (the `components/` folder and the two YAML files) next to your configs.
3. Copy `secrets.yaml.example` to `secrets.yaml` and fill in your Wi-Fi, a fresh API encryption key and an OTA password.
4. Edit `arcelik-ac.yaml`: `name`, `friendly_name`.
5. Compile:
   ```
   esphome compile arcelik-ac.yaml
   ```
   The image to flash is `firmware.factory.bin`; the compile log prints its path
   (with ESPHome 2026.11: `.esphome/build/<name>/build/firmware.factory.bin`). In the Home Assistant
   add-on: Install -> Manual download -> **Factory format**.

Notes on the config:
- ESP32-SOLO-1 is **single core**: the config uses the ESP-IDF framework with `CONFIG_FREERTOS_UNICORE: y`.
  The Arduino framework's default build will not boot on it.
- `logger: baud_rate: 0` keeps the hardware UART free for the AC. Read logs over Wi-Fi (`esphome logs`).
- `api: reboot_timeout: 0s` so the module never reboots (and never interrupts the AC) when Home Assistant is down.
- Resource use on the module: about 24 % RAM, 47 % flash.

## First flash (wired)

Same wiring as the [backup](03-backup.md): USB-TTL at 3.3 V on the 6-pad header, IO0 bridged to GND while
powering up, J1 unplugged.

```
esptool --port COM3 --before no-reset --after no-reset -b 460800 write-flash 0x0 firmware.factory.bin
```

Remove the IO0 bridge and replug. The module boots ESPHome and tries to join Wi-Fi. If it keeps rebooting
on adapter power, that is the 3.3 V brown-out when Wi-Fi starts: install it in the AC and it will be fine.

Every later update goes over Wi-Fi (OTA). The header is only needed again to restore the stock firmware.

## Install in the AC

1. Unplug the AC from mains.
2. Plug the module back into the blue connector, refit it, and power the AC.
3. The ESPHome log should show the handshake: hello, the AC's ACK, the queries, then `Link state: running`.
   The Wi-Fi icon on the AC display turns on when the ESP has Wi-Fi.
4. In our test the AC accepted the ESPHome module right away. If the AC ignores the module (no ACK to the
   hello, link stays in `hello`), press **Turbo/Jet ("hızlı") + Silent ("sessiz")** on the IR remote together
   once. This tells the AC a module is present; the stock firmware would enter pairing mode, ESPHome just shows
   the frame in the `AC Message` sensor.

If the ESP reboots while the AC keeps running, the AC may not answer the hello again; the component then
continues after 15 s once it sees AC traffic.

## Home Assistant

The device is discovered under Settings -> Devices & services -> ESPHome. Use your API encryption key.

Entities: the climate entity, `Indoor Unit Temperature`, `Power` (W), `Energy` (kWh, integration of power),
Wi-Fi signal, uptime, link state, last frame and the raw diagnostic sensors.

### Moving from the HomeWhiz integration

- Remove the AC from the HomeWhiz integration (and the HomeWhiz app) first, so nothing fights over it.
- You can keep your dashboards and automations: rename the new climate entity to the old entity id
  (Settings -> Entities -> the new entity -> Entity ID). AC "auto" is exposed as HA `auto`, like the HomeWhiz entity.
- Keep the original module (or your backup) as a fallback.

## Testing without an AC

`esphome/test/` contains a fake AC on a pseudo-terminal and a driver script, to run the component with the
ESPHome `host` platform on Linux/macOS. See [esphome/test/README.md](../esphome/test/README.md).

## Troubleshooting

| Symptom | Check |
|---|---|
| esptool: "No serial data received" | Pogo contact (reseat), TX/RX swapped, IO0 not held low at power-up, adapter not at 3.3 V |
| Module reboots on the bench | 3.3 V supply too weak for Wi-Fi; test in the AC or feed 12 V on J1 |
| `Link state: hello` forever | Remote pairing combination (Turbo/Jet + Silent together); UART pins swapped (TX GPIO17 / RX GPIO16 on PCB 5401374211) |
| Commands `command_failed` | AC not ACKing: check `Last AC Frame`, check wiring |
| Temperature jumps after boost off | Expected AC behaviour; the component restores mode/fan/temp right after |

## Restore stock firmware

```
esptool --port COM3 --before no-reset -b 460800 write-flash 0 module-flash-1.bin
```
