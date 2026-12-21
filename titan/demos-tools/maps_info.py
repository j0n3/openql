#!/usr/bin/env python3
"""Step 4: which maps are available locally (Steam pk3s, workshop pk3s, game-home pk3s) and which BSPs
contain lava / slime / water brushes (shader lump content flags, read from the pk3 in memory)."""
import json, os, sqlite3, struct, sys, zipfile
sys.path.insert(0, '/mnt/4TB/ioquakelive-videos/tools/demoparse')
import maps
CONTENTS_LAVA, CONTENTS_SLIME, CONTENTS_WATER = 8, 16, 32
idx = maps.index()   # {map: [(pk3, member, workshop id or None)]}

def where(p):
    if p.startswith(maps.QL): return 'steam-stock'
    if p.startswith(maps.WORKSHOP): return 'workshop'
    return 'game-home'

def liquids(pk3, member):
    with zipfile.ZipFile(pk3) as z:
        data = z.read(member)
    if data[:4] != b'IBSP': return None
    off, ln = struct.unpack_from('<ii', data, 8 + 1 * 8)   # lump 1 = shaders
    out = {'lava': [], 'slime': [], 'water': []}
    for i in range(ln // 72):
        name, sflags, cont = struct.unpack_from('<64sii', data, off + i * 72)
        name = name.split(b'\0')[0].decode('latin-1')
        if cont & CONTENTS_LAVA: out['lava'].append(name)
        if cont & CONTENTS_SLIME: out['slime'].append(name)
        if cont & CONTENTS_WATER: out['water'].append(name)
    return out

used = set()
for dbp in ('/mnt/500ssd/ioquakelive/db/demos.sqlite', '/home/j0n3/showcase/scout/demos/index/new.sqlite'):
    db = sqlite3.connect('file:%s?mode=ro' % dbp, uri=True)
    used |= {(m or '').lower() for (m,) in db.execute('select distinct map from demos')}
res = {}
for m in sorted(used):
    c = idx.get(m)
    if not c:
        res[m] = {'available': False}
        continue
    c = sorted(c, key=lambda x: (x[2] is not None, x[0]))
    info = {'available': True, 'where': sorted({where(p) for p, _, _ in c}), 'pk3': c[0][0]}
    try:
        lq = liquids(c[0][0], c[0][1])
        info.update({k: sorted(set(v)) for k, v in lq.items()} if lq else {})
    except Exception as e:
        info['liquid_error'] = repr(e)
    res[m] = info
json.dump(res, open('/home/j0n3/showcase/scout/demos/maps.json', 'w'), indent=1)
print(len(used), 'maps used;', sum(v['available'] for v in res.values()), 'available;',
      'lava:', sorted(k for k, v in res.items() if v.get('lava')))
print('slime:', sorted(k for k, v in res.items() if v.get('slime')))
print('unavailable:', sorted(k for k, v in res.items() if not v['available']))
