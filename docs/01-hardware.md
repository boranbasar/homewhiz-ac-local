# 1. Hardware

## Identification

| Item | Value |
|---|---|
| Kit | HomeWhiz "Kablosuz Bağlantı Kiti" (wireless connection kit), stock no. 540156500(1) |
| Module P/N | 5401397810 |
| PCB | **5401374211**, Arçelik + LG logos, silkscreen rev "v5.0.1" |
| MCU module | **Espressif ESP32-SOLO-1** (chip ESP32-S0WD rev 1.0, single core, 4 MB flash) |
| Power | 12 V from the AC, onboard buck U2 + L1 to 3.3 V (feedback divider 33k / 10k) |
| UART to AC | ESP GPIO17 (TX) via R3 100 Ω, GPIO16 (RX) via R4 100 Ω, no level shifter |
| Stock firmware | ESP-IDF v4.0-dev project `homewhiz-ac`, app v0.0.18 (reports SW 0.0.21) |
| Security | No flash encryption, no secure boot (on the units we checked: check yours) |

| Front, ESP antenna up | Back |
|---|---|
| ![front](images/module-front-esp-up.jpg) | ![back](images/module-back.jpg) |

(The QR code on the ESP32 shield is blurred in these photos.)

## J1: the cable to the AC

The module has a 4-pin JST-style header J1. The cable goes to a **blue inline connector** inside the indoor
unit, next to the display board (module side male, AC side female).

![Blue inline connector inside the indoor unit](images/indoor-unit-connector.jpg)

| Wire | Function | Notes |
|---|---|---|
| red | +12 V | measured 11.8 V |
| black | GND | |
| white | AC -> module (ESP **RX**, GPIO16 via R4) | |
| green | module -> AC (ESP **TX**, GPIO17 via R3) | idles at about 5 V with the module unplugged (pull-up on the AC side) |

UART: **9600 baud, 8N1**. The stock design connects the ESP pins to the AC lines through the 100 Ω resistors
only. The AC side is pulled up to about 5 V, so for a sniffer use an adapter that tolerates 5 V on RX.

> The colour order on the connector can differ between production runs. Verify with a multimeter:
> red-black = 12 V with the AC powered; green should idle high with the module unplugged.

## 6-pad programming header

Right below the ESP32 (when the board is held with the antenna **up**) there are 6 bare pads in 2 rows of 3.
They carry the ESP32's UART0 and boot pins, so the module can be backed up and flashed without soldering
(pogo pins, a probe jig, or Dupont pins held in place).

![6-pad header close-up](images/pad-header-closeup.jpg)

| | left | middle | right |
|---|---|---|---|
| **top row** | GND (module pin 38) | IO0 (pin 25) | EN (pin 3) |
| **bottom row** | 3V3 (pin 2) | TXD0 / GPIO1 (pin 35) | RXD0 / GPIO3 (pin 34) |

Traced by continuity from each pad to the ESP32-SOLO-1 castellated pins. Check GND and 3V3 with a
multimeter before you power anything.

## Alternative: probe the module's own pins

If your board revision has no pads, the same signals are on the ESP32-SOLO-1 castellations.
With the antenna pointing **left** (as in the overview photo), the top row, counted from the antenna end:

| Top-row pad | Module pin | Signal |
|---|---|---|
| 1 | 38 | GND |
| 4 | 35 | TXD0 |
| 5 | 34 | RXD0 |
| 11 | 28 | GPIO17 (to R3, UART to AC) |
| 12 | 27 | GPIO16 (to R4, UART from AC) |
| 14 | 25 | IO0 |

On the bottom row (left side of the module in its datasheet orientation): pad 1 = pin 1 GND, pad 2 = pin 2 3V3,
pad 3 = pin 3 EN. See the ESP32-SOLO-1 datasheet for the full pinout.
