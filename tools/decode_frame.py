#!/usr/bin/env python3
"""Decode Arcelik/LG AC <-> Wi-Fi module UART frames.

Usage:
  python decode_frame.py "04 00 00 00 65 02 01 1F 07 7E 46 7E 86 7F 90 34 1D 45"
  python decode_frame.py --build 65 02 01 1F "7D C0"      # build a frame with a valid CRC

Frame: 04 00 00 00 | ADDR | CLASS | CMD | SEQ | LEN | PAYLOAD[LEN] | CRC16 (XMODEM, big-endian)
"""
import sys

ADDR = {0x65: "module", 0x87: "AC"}
CMD = {0x01: "set / capability dump", 0x02: "query / heartbeat", 0x03: "module status",
       0x04: "state report", 0x10: "ACK"}
KNOWN = {
    0x7DC0: "power (nibble 0 off / 1 on)",
    0x7E40: "mode (0 cool, 1 dry, 2 fan, 4 heat, 6 auto)",
    0x7E80: "fan (2..6, 8 = natural/chaos)",
    0x7F40: "indoor temperature (value / 2 = degC)",
    0x7F80: "target temperature (value / 2 = degC)",
    0xC840: "swing (len 1 + 0x64 = vertical, len 0 = off)",
    0xC8C0: "boost / jet (nibble 1 on / 0 off)",
    0xACC0: "power draw, W (about every 49 s)",
    0x8C80: "energy counter high",
    0x8CC0: "energy counter low (0..99)",
    0xAA40: "link: hello / heartbeat / Wi-Fi LED",
}


def crc16_xmodem(data: bytes) -> int:
    c = 0
    for b in data:
        c ^= b << 8
        for _ in range(8):
            c = ((c << 1) ^ 0x1021) & 0xFFFF if c & 0x8000 else (c << 1) & 0xFFFF
    return c


def fields(p: bytes):
    """Yield (id, len, value) for each TLV field.

    The first two bytes form a 16-bit word: bits 15..6 = field id (word & 0xFFC0),
    bits 5..4 = number of extra value bytes (0, 1, 2, or 3 meaning 4),
    bits 3..0 = a value nibble that is prepended to the extra bytes.
    """
    i = 0
    while i + 2 <= len(p):
        w = p[i] << 8 | p[i + 1]
        fid, lc, nib = w & 0xFFC0, (w >> 4) & 3, w & 0xF
        extra = 4 if lc == 3 else lc
        val = nib
        for b in p[i + 2:i + 2 + extra]:
            val = val << 8 | b
        yield fid, extra, val
        i += 2 + extra


def decode(hexstr: str):
    f = bytes.fromhex(hexstr.replace(",", " "))
    if f[:4] != b"\x04\x00\x00\x00" or len(f) < 11:
        print("not a frame")
        return
    addr, cls, cmd, seq, ln = f[4:9]
    payload, crc = f[9:9 + ln], int.from_bytes(f[9 + ln:11 + ln], "big")
    ok = crc16_xmodem(f[:9 + ln]) == crc
    print(f"from {ADDR.get(addr, hex(addr))}  class {cls:02X}  cmd {cmd:02X} ({CMD.get(cmd, '?')})  "
          f"seq {seq:02X}  len {ln}  crc {'OK' if ok else 'BAD'}")
    for fid, extra, val in fields(payload):
        print(f"  {fid:04X}  +{extra}B  value {val:<8} {KNOWN.get(fid, '')}")


def build(addr, cls, cmd, seq, payload_hex):
    p = bytes.fromhex(payload_hex)
    f = bytes([4, 0, 0, 0, int(addr, 16), int(cls, 16), int(cmd, 16), int(seq, 16), len(p)]) + p
    c = crc16_xmodem(f)
    print((f + bytes([c >> 8, c & 0xFF])).hex(" ").upper())


if __name__ == "__main__":
    if len(sys.argv) >= 2 and sys.argv[1] == "--build":
        build(*sys.argv[2:7])
    elif len(sys.argv) == 2:
        decode(sys.argv[1])
    else:
        print(__doc__)
