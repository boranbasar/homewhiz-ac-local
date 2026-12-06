#!/usr/bin/env python3
"""Watch and control a STOCK HomeWhiz AC Wi-Fi module over the LAN (port 1906).

Standard library only. See docs/07-local-tcp.md.

    python hw_local.py <module-ip>                  # watch state
    python hw_local.py <module-ip> --write 35 50    # target 25 C (config index 35, x0.5)
    python hw_local.py <module-ip> --raw            # also print the full wfa array

Nothing is written unless you pass --write. Ctrl+C to stop.
"""

import argparse
import json
import socket
import sys
import time

OFFSET = 26  # wfa position = config index - 26
MODES = {0: "cool", 1: "dry", 2: "fan", 4: "heat", 6: "auto"}


def field(wfa, config_index):
    pos = config_index - OFFSET
    return wfa[pos] if 0 <= pos < len(wfa) else None


def decode(wfa):
    power = field(wfa, 43)
    mode = field(wfa, 34)
    target = field(wfa, 35)
    room = field(wfa, 40)
    return (
        f"power={'on' if power == 10 else 'off' if power == 20 else power}  "
        f"mode={MODES.get(mode, mode)}  "
        f"target={target / 2 if target is not None else None}C  "
        f"fan={field(wfa, 36)}  jet={field(wfa, 37)}  vane={field(wfa, 38)}  "
        f"room={room / 2 if room is not None else None}C"
    )


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("ip")
    ap.add_argument("--port", type=int, default=1906)
    ap.add_argument("--write", nargs=2, type=int, metavar=("INDEX", "VALUE"),
                    help="config index and raw value")
    ap.add_argument("--raw", action="store_true", help="print the full wfa array")
    args = ap.parse_args()

    s = socket.create_connection((args.ip, args.port), timeout=10)
    s.settimeout(2.0)
    print(f"Connected to {args.ip}:{args.port} (Ctrl+C to stop)")

    def send(obj):
        msg = json.dumps(obj)
        print(f">>> {msg}")
        s.sendall(msg.encode())

    if args.write:
        idx, val = args.write
        send({"type": "write", "prm": f"[{idx},{val}]"})
    send({"type": "fread"})

    dec = json.JSONDecoder()
    buf, last, quiet = "", None, 0.0
    while True:
        try:
            chunk = s.recv(4096)
        except socket.timeout:
            quiet += 2.0
            if quiet >= 30:
                send({"type": "fread"})
                quiet = 0.0
            continue
        if not chunk:
            print("Device closed the connection.")
            return
        quiet = 0.0
        buf += chunk.decode("utf-8", "replace")
        while True:
            buf = buf.lstrip()
            if not buf:
                break
            try:
                obj, end = dec.raw_decode(buf)
            except json.JSONDecodeError:
                break
            buf = buf[end:]
            if obj.get("type") == "statereported" and isinstance(obj.get("wfa"), list):
                wfa = obj["wfa"]
                if wfa != last:
                    last = wfa
                    print(f"[{time.strftime('%H:%M:%S')}] {decode(wfa)}")
                    if args.raw:
                        print(f"           wfa={wfa}")
            else:
                print(f"[{time.strftime('%H:%M:%S')}] {json.dumps(obj)}")


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        print("\nStopped.")
    except OSError as e:
        print(f"ERROR: {e}", file=sys.stderr)
        sys.exit(1)
