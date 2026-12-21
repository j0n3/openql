#!/usr/bin/env python3
"""bsp_beams.py MAP [regex] - where a stock map's light beams / god rays are: surfaces whose shader matches,
clustered by shared space, with bbox, size and floor contact (bottom z). For ch08 camera placement."""
import re, struct, sys, zipfile
z = zipfile.ZipFile("/home/j0n3/.steam/steam/steamapps/common/Quake Live/baseq3/pak00.pk3")
m = sys.argv[1]
pat = re.compile(sys.argv[2] if len(sys.argv) > 2 else r"sfx/beam|beam_dusty|spotlamp/beam|godray")
d = z.read("maps/%s.bsp" % m)
L = lambda i: struct.unpack_from("<ii", d, 8 + 8 * i)
so, sl = L(1); vo, vl = L(10); fo, fl = L(13)
sh = [d[so + i:so + i + 64].split(b"\0")[0].decode("latin-1").lower() for i in range(0, sl, 72)]
verts = [struct.unpack_from("<3f", d, vo + i) for i in range(0, vl, 44)]
boxes = []
for i in range(0, fl, 104):
    s, _, st, fv, nv = struct.unpack_from("<5i", d, fo + i)
    if pat.search(sh[s]):
        p = verts[fv:fv + nv]
        boxes.append([sh[s], [min(v[k] for v in p) for k in range(3)], [max(v[k] for v in p) for k in range(3)]])
cl = []
for name, lo, hi in boxes:
    for c in cl:
        if all(lo[k] <= c[2][k] + 8 and hi[k] >= c[1][k] - 8 for k in range(3)):
            c[1] = [min(c[1][k], lo[k]) for k in range(3)]; c[2] = [max(c[2][k], hi[k]) for k in range(3)]; c[3] += 1
            break
    else:
        cl.append([name, lo, hi, 1])
for name, lo, hi, n in cl:
    ctr = [(lo[k] + hi[k]) / 2 for k in range(3)]
    print("%-36s n=%-3d center %5d %5d %5d  size %4d %4d %4d  z %d..%d" % (name, n, *ctr, *(hi[k] - lo[k] for k in range(3)), lo[2], hi[2]))
