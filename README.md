# Local ESPHome control for Arcelik / Beko HomeWhiz air conditioners

> [!CAUTION]
> **Disclaimer: for information and educational purposes only.**
> - Air conditioners run on **230 V mains**. Opening the indoor unit can expose you to lethal voltages and
>   create a risk of electric shock or fire. Always unplug the AC from mains before opening it. If you are not
>   qualified to work on mains-powered equipment, have a qualified person do it.
> - Opening the unit or reflashing the Wi-Fi module **voids your warranty** and can permanently damage the
>   module or the air conditioner.
> - This is an unofficial project, **not affiliated with, endorsed or supported by** Arçelik, Beko, LG
>   Electronics or HomeWhiz. All trademarks belong to their owners.
> - Everything here is provided **"as is", without any warranty**. You follow it entirely at your own risk.
>   **You alone are responsible** for any damage, injury, data loss or other consequences. The author accepts
>   no responsibility or liability whatsoever.

Arcelik (and Beko, Grundig, ...) split air conditioners with the **HomeWhiz "Kablosuz Bağlantı Kiti"** Wi-Fi kit
are cloud-only out of the box. The Wi-Fi module inside the indoor unit is a small board with an
**ESP32-SOLO-1**, and the AC talks to it over a plain UART using the **LG RAC serial protocol**
(these units come from the Arcelik-LG joint venture).

This repository documents how the module was reverse engineered and gives you an **ESPHome external
component** that replaces the stock firmware, so the AC shows up in Home Assistant as a normal, fully local
`climate` entity: no cloud, no app, no account.

![Module overview](docs/images/module-overview-annotated.jpg)

## What works

- Power, mode (cool / heat / dry / fan only / auto), target temperature 18-30 °C, fan speed (2-6 + natural),
  vertical swing, boost/jet preset.
- Indoor (room) temperature from the AC's own sensor.
- Power draw in W, reported by the AC itself, plus an energy (kWh) sensor.
- Changes made with the IR remote or the panel are reflected in Home Assistant.
- The Wi-Fi icon on the AC display follows the ESP's Wi-Fi state.
- Raw diagnostic sensors for still-undecoded fields (fan rpm, coil/outdoor temperatures) and an event for
  frames the component does not understand, to help decode the rest.

> [!TIP]
> **Don't want to flash?** The stock module already serves a local JSON socket on port 1906 that can read and
> write the AC, no cloud needed. See [local control of a stock module](docs/07-local-tcp.md).

Tested on an Arcelik 9000 BTU R32 indoor unit (model family 09326 A) with module PCB **5401374211**
(kit P/N 5401397810), ESPHome 2026.11.2 / ESP-IDF 5.5.6.

## The short version

1. Open the module, find the 6-pad programming header ([hardware](docs/01-hardware.md)).
2. Connect a 3.3 V USB-TTL adapter, back up the stock flash twice and check that encryption / secure boot are
   off ([backup](docs/03-backup.md)).
3. Build the ESPHome firmware from [`esphome/`](esphome/) and flash it over the same header
   ([ESPHome](docs/06-esphome.md)).
4. Put the module back in the AC. Usually it just works. If the AC ignores it, press **Turbo/Jet + Silent**
   on the remote together once (the module pairing combination).
5. Adopt it in Home Assistant.

You can always go back: write your backup to restore the stock HomeWhiz firmware.

## Documentation

| # | Topic |
|---|---|
| 1 | [Hardware: module ID, connector, programming header, pin map with photos](docs/01-hardware.md) |
| 2 | [Sniffing the AC <-> module UART (Saleae / USB-TTL tap)](docs/02-sniffing.md) |
| 3 | [Backing up the stock firmware with esptool, eFuse check](docs/03-backup.md) |
| 4 | [Protocol: framing, CRC, TLV fields, command map](docs/04-protocol.md) |
| 5 | [What the stock firmware revealed](docs/05-firmware-analysis.md) |
| 6 | [ESPHome component: build, flash, install, pairing, Home Assistant migration](docs/06-esphome.md) |
| 7 | [Local control of a stock module over the LAN (no flashing)](docs/07-local-tcp.md) |

Tools: [`tools/`](tools/) has a frame decoder/builder, the CRC search script, Saleae capture and packet
grouping scripts. [`esphome/test/`](esphome/test/) has a fake AC on a pseudo-terminal for testing the
component on a PC with the ESPHome `host` platform.

## Related work

- [grimmaldus/LGE-Serial-protocol](https://github.com/grimmaldus/LGE-Serial-protocol): LG RAC serial protocol notes.
- [anszom/rethink](https://github.com/anszom/rethink): local replacement for LG ThinQ appliances.

## Safety notes

See the disclaimer at the top. In addition: never connect 12 V from the AC and 3.3 V from a USB adapter to the
module at the same time. No stock firmware or flash dumps are distributed here: back up your own module first.

## License

- Code (`esphome/`, `tools/`): [MIT](LICENSE)
- Documentation and images (`docs/`, this README): [CC BY 4.0](LICENSE-docs)
