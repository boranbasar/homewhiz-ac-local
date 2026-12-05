"""Group decoded UART bytes into packets (gap > 5 ms = new packet).
Usage: python packets.py <capture_dir>  -> writes packets.txt and prints summary.
"""
import csv, sys, os, collections

d = sys.argv[1]
rows = list(csv.DictReader(open(os.path.join(d, "decoded.csv"))))
pk = []  # (t, src, [bytes])
last = {}
for r in rows:
    if r.get("type") != "data":
        continue
    src, t = r["name"], float(r["start_time"])
    b = r["data"]
    if src in last and t - last[src][0] < 0.005:
        last[src][1].append(b)
    else:
        cur = [b]
        pk.append((t, src, cur))
        last[src] = (t, cur)
    last[src] = (t, last[src][1])

def fmt(bs):
    return " ".join(x.replace("0x", "") for x in bs)

with open(os.path.join(d, "packets.txt"), "w") as f:
    prev = {}
    for t, src, bs in sorted(pk, key=lambda p: p[0]):
        s = fmt(bs)
        mark = "" if prev.get(src) == s else "  *"
        prev[src] = s
        f.write(f"{t:9.3f} {src:6} [{len(bs):2}] {s}{mark}\n")

c = collections.Counter((src, fmt(bs)) for _, src, bs in pk)
print(f"{len(pk)} packets, {len(c)} unique")
for (src, s), n in c.most_common(40):
    print(f"{n:5} {src:6} {s}")
