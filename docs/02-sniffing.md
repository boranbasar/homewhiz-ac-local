# 2. Sniffing the AC <-> module UART

You only need this if you want to verify the protocol on your own unit or decode more fields.
The component in this repository already implements everything described in [the protocol notes](04-protocol.md).

## Safety first

- Unplug the AC from mains while you wire anything inside the indoor unit.
- Use a **laptop on battery** for the logic analyzer / USB-TTL, so the laptop's earth and the AC's ground
  cannot form a loop.
- Listen only. Connect GND and the analyzer **inputs**; leave the adapter's TX and 3V3/5V pins unconnected.

## Breadboard tap

The blue inline connector makes this easy: Dupont pins fit the AC-side female sockets.

1. Unplug the blue connector.
2. From the 4 AC-side sockets, run male-male Dupont wires to 4 separate breadboard rows (note the colours).
3. From the module's 4 male pins, run female-male Dupont wires into the **same** 4 rows.
   The module is now connected to the AC through the breadboard.
4. Analyzer GND to the black row, CH0 to the green row (module -> AC), CH1 to the white row (AC -> module).

![Tap wiring](images/wiring-sniff.svg)

Back-probing the connector with needles beside the wires also works, but the breadboard is more reliable.

## Capturing

- **Saleae Logic**: 2 digital channels at 2 MS/s or more, *Async Serial* analyzer, 9600 8N1, LSB first,
  non-inverted. `tools/saleae_capture.py` automates a timed capture and exports `decoded.csv`
  (needs Logic 2 with the automation API enabled, `pip install logic2-automation`).
- **USB-TTL instead**: two adapters, each with only GND and RX connected (one on green, one on white),
  and a serial terminal in hex mode at 9600 8N1 (CoolTerm, RealTerm, `pyserial`).

Then group bytes into frames (a gap > 5 ms starts a new frame):

```
python tools/group_packets.py <capture_dir>     # reads decoded.csv, writes packets.txt
python tools/decode_frame.py "04 00 00 00 87 02 04 2E 06 7F 50 32 CC 50 5F 9F 83"
```

## A good capture plan

Record one long capture and write down the clock time of every action:

1. AC unplugged, start the capture, plug the AC in (captures the boot handshake).
2. From the official app, change **one thing at a time**, about 20 s apart: off, on, each mode, each fan speed,
   a few temperatures, swing on/off, boost on/off.
3. Use the IR remote for a few changes too (shows how unsolicited state reports look).
4. If you want to capture the pairing message, press Turbo/Jet + Silent on the remote together (the pairing combination).

Matching the timestamps against the frames is enough to map every command. That is how the table in
[the protocol notes](04-protocol.md) was built.
