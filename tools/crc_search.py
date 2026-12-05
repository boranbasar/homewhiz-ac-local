# Brute-force search for the CRC variant used by the frames below (found: CRC-16/XMODEM over the whole frame, big-endian).
import itertools
pk=["04 00 00 00 65 02 01 1E 02 7D C0 CA 3F","04 00 00 00 65 02 01 1F 07 7E 46 7E 86 7F 90 34 1D 45","04 00 00 00 87 02 10 1E 00 57 9C","04 00 00 00 87 01 02 01 02 AA 42 60 3E"]
pk=[bytes.fromhex(p) for p in pk]
def crc(data,poly,init,refin,refout,xorout):
    c=init
    for b in data:
        if refin: b=int('{:08b}'.format(b)[::-1],2)
        c^=b<<8
        for _ in range(8):
            c=((c<<1)^poly)&0xFFFF if c&0x8000 else (c<<1)&0xFFFF
    if refout: c=int('{:016b}'.format(c)[::-1],2)
    return c^xorout
for poly in [0x1021,0x8005,0x3D65,0x0589,0x8BB7,0xA097,0xC867,0x0805,0x5935,0x755B,0x1DCF]:
  for init in [0,0xFFFF,0x1D0F,0x89EC,0xC6C6]:
    for refin,refout in [(0,0),(1,1)]:
      for xo in [0,0xFFFF]:
        for start in range(0,8):
          for order in ('be','le'):
            ok=True
            for p in pk:
              c=crc(p[start:-2],poly,init,refin,refout,xo)
              v=int.from_bytes(p[-2:],'big' if order=='be' else 'little')
              if c!=v: ok=False;break
            if ok: print(hex(poly),hex(init),refin,hex(xo),'start',start,order)
