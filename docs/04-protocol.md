# 4. Protocol

The AC and the module speak the **LG RAC serial protocol** (the same one LG's own Wi-Fi dongles use) at
**9600 baud, 8N1**. There is no authentication and no module ID: anything that sends the right frames is
accepted, which is why a replacement firmware works.

## Frame

```
04 00 00 00 | ADDR | CLASS | CMD | SEQ | LEN | PAYLOAD[LEN] | CRC16
```

| Byte | Meaning |
|---|---|
| `04 00 00 00` | start / header |
| ADDR | sender: `65` = module, `87` = AC |
| CLASS | `01` during boot / link handling, `02` normal traffic |
| CMD | `01` set (module -> AC; AC uses it for its capability dump), `02` query / heartbeat, `03` module status (Wi-Fi LED), `04` state report (AC -> module), `10` ACK |
| SEQ | rolling sequence number, per direction; an ACK echoes the SEQ it acknowledges |
| LEN | payload length |
| CRC16 | **CRC-16/XMODEM** (poly 0x1021, init 0x0000, no reflection, xorout 0) over the whole frame from the leading `04`, sent big-endian |

Example, module turning the AC off:

```
04 00 00 00 65 02 01 1E 02 7D C0 CA 3F
            |  |  |  |  |  |---| |---| CRC
            |  |  |  |  |  payload: field 7DC0 = power off
            |  |  |  |  LEN 2
            |  |  |  SEQ 1E
            |  |  CMD 01 (set)
            |  CLASS 02
            module
```

`tools/decode_frame.py` decodes frames and builds new ones with a valid CRC.

## Link behaviour

- The AC sends a heartbeat about every 0.4 s: `04 00 00 00 87 01 02 01 02 AA 42 60 3E`.
- The AC sends every state report up to **3 times** until the module ACKs it with
  `65 01 10 <SEQ> 00` (+ CRC). The module must ACK every report.
- The AC ACKs each module command with `87 02 10 <SEQ> 00`.

## Boot handshake (what the stock module does, and the component replays)

1. Module sends hello `65 01 01 SEQ 02 AA 43` every 0.3 s until the AC ACKs (took about 8 s after power-up).
2. AC sends a full state report.
3. Module queries functions: `65 02 02 SEQ 02 7D 41`. AC answers with a long capability dump (`87 02 01 ...`).
4. Module queries settings: `65 02 02 SEQ 02 7D 42`. AC answers with a complete state report.
5. Module sets the Wi-Fi icon: `65 01 03 SEQ 02 AA C0` (`AA C1` / `AA C0` toggles the icon), and queries `E6 00`.
6. From then on: heartbeats, state reports + ACKs, commands + ACKs.

Excerpt from a real capture (direction labels added):

```
74.191 module->AC  04 00 00 00 65 01 01 10 02 AA 43 8B DE          hello
76.591 module->AC  04 00 00 00 65 01 01 18 02 AA 43 0E 1D          hello
76.609 AC->module  04 00 00 00 87 01 10 01 00 DF 0D                ACK
76.826 AC->module  04 00 00 00 87 02 04 01 1F 7E 46 7D C1 7E 86 7F 50 32 7F 90 34 ...   state report
78.342 module->AC  04 00 00 00 65 02 02 19 02 7D 41 F4 69          query functions
78.442 AC->module  04 00 00 00 87 02 01 02 4F B0 01 B0 50 77 ...   capability dump
79.351 module->AC  04 00 00 00 65 02 02 1A 02 7D 42 5F D6          query settings
80.491 module->AC  04 00 00 00 65 01 03 1B 02 AA C0 70 A9          Wi-Fi icon
```

## Payload: TLV fields

The payload is a list of fields. Each field starts with a 16-bit big-endian word:

| Bits | Meaning |
|---|---|
| 15..6 | field id (`word & 0xFFC0`) |
| 5..4 | number of extra value bytes: 0, 1, 2, or 3 = 4 bytes |
| 3..0 | value nibble, prepended to the extra bytes |

So `7E 46` = field `7E40` with value 6 (no extra bytes), and `7F 90 34` = field `7F80`, one extra byte,
value 0x34 = 52.

## Field map

| Field | Bytes on the wire | Meaning |
|---|---|---|
| `7DC0` | `7D C0` / `7D C1` | power off / on |
| `7E40` | `7E 4m` | mode: m = 0 cool, 1 dry, 2 fan only, 4 heat, 6 auto |
| `7E80` | `7E 8f` | fan: f = 2..6 speed, 8 = natural ("chaos swing") |
| `7F80` | `7F 90 tt` | target temperature, tt = °C x 2 (0x34 = 26 °C) |
| `7F40` | `7F 50 tt` | indoor (room) temperature, tt = °C x 2 (AC -> module) |
| `C840` | `C8 50 64` / `C8 40` | vertical swing on / off |
| `C8C0` | `C8 C1` / `C8 C0` | boost (jet) on / off |
| `ACC0` | 2 bytes | **power draw in W**, sent about every 49 s: 0 off, ~50-70 fan only, 340-670 with compressor |
| `8C80` + `8CC0` | 1 + 1 byte | energy counter (`8C80` x 100 + `8CC0`), resets at power-up, unit unverified |
| `CC40` | `CC 50 xx` | temperature-like value, changes every few seconds (coil?), scale unknown |
| `BF40` / `BF80` / `C000` | 2 / 1 / 1 bytes | indoor fan target / actual speed (rpm?) |
| `CAC0`, `CB00`, `CC80`, `CC00` | 1 byte | slow temperature-like values (coil / outdoor?), scale unknown |
| `AA40` | `AA 42` / `AA 43` / `AA C0` / `AA C1` | link: AC heartbeat / module hello / Wi-Fi icon off / on |

## Command map (module -> AC, CMD 01)

The official app always sends mode, fan and temperature together:

| Action | Payload |
|---|---|
| off | `7D C0` |
| on, auto, 26 °C, fan 6 | `7E 46 7E 86 7F 90 34` |
| cool | `7E 40 7E 86 7F 90 24` |
| heat | `7E 44 7E 86 7F 90 3C` |
| dry | `7E 41 7E 86 7F 90 34` |
| fan only | `7E 42 7E 86 7F 90 32` |
| fan 2 / 3 / 4 / 5 / 6 / natural | `7E 82` / `83` / `84` / `85` / `86` / `88` (with mode + temp) |
| 20 °C / 27 °C / 30 °C | `7F 90 28` / `7F 90 36` / `7F 90 3C` (with mode + fan) |
| swing vertical / off | `C8 50 64` / `C8 40` |
| boost on / off | `C8 C1` / `C8 C0` |

Notes:
- Sending a mode turns the AC on; there is no separate "on" needed.
- On a mode change the app also sends its own default temperature for that mode (cool 18 °C, auto 22 °C).
- After **boost off** the AC fell back to cool 18 °C by itself. The component re-sends mode, fan and temperature
  after boost off to restore the previous state.
- Not seen yet: horizontal swing, sleep, display light, error codes, the pairing message. Captures welcome.
