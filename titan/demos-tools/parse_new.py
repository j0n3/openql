#!/usr/bin/env python3
"""Step 2: run tools/demoparse on the demos that are not in demos.sqlite / index_raw.
Writes index/<name>.jsonl, index/meta/<name>.json, index/manifest.json (name -> path).
BSPs: reuse index_raw/bsp read-only when present, else extract into index/bsp/."""
import concurrent.futures as cf, hashlib, json, os, subprocess, sys
sys.path.insert(0, '/mnt/4TB/ioquakelive-videos/tools/demoparse')
import maps
BIN = '/mnt/4TB/ioquakelive-videos/tools/demoparse/build/demoparse'
OUT = '/home/j0n3/showcase/scout/demos/index'
RAWBSP = '/mnt/4TB/ioquakelive-videos/index_raw/bsp'
os.makedirs(OUT + '/meta', exist_ok=True)
inv = json.load(open('/home/j0n3/showcase/scout/demos/inventory.json'))
todo = [d for d in inv['demos'] if d['indexed'] is None]
old = json.load(open(OUT + '/manifest.json')) if os.path.exists(OUT + '/manifest.json') else {}
known = {p: n for n, p in old.items()}
names, manifest = set(old), dict(old)
for d in sorted(todo, key=lambda d: d['path']):
    if d['path'] in known: continue
    base = os.path.basename(d['path'])[:-6]
    n = base if base not in names else base + '__' + hashlib.sha1(d['path'].encode()).hexdigest()[:8]
    names.add(n); manifest[n] = d['path']

def bsp(info):
    mp = (info.get('map') or '').lower()
    ws = (info.get('workshop') or '').split()
    if not mp: return None
    for w in ws + ['base']:
        p = os.path.join(RAWBSP, '%s-%s.bsp' % (mp, w))
        if os.path.exists(p): return p
    return maps.bsp_for(mp, ws, cache=OUT + '/bsp')

def one(item):
    n, path = item
    meta = os.path.join(OUT, 'meta', n + '.json')
    if os.path.exists(meta): return n, 'skip'
    try:
        info = json.loads(subprocess.run(['timeout', '60', BIN, '-i', path], capture_output=True, text=True).stdout or '{}')
    except Exception:
        info = {}
    cmd = ['timeout', '300', 'nice', '-n', '10', BIN, '-o', os.path.join(OUT, n + '.jsonl'), '-m', meta]
    b = None
    try: b = bsp(info)
    except Exception as e: pass
    if b: cmd += ['-b', b]
    r = subprocess.run(cmd + [path], capture_output=True, text=True)
    return n, 'rc=%d bsp=%s %s' % (r.returncode, bool(b), r.stderr.strip()[-200:])

maps.index()
json.dump(manifest, open(OUT + '/manifest.json', 'w'), indent=0)
with cf.ThreadPoolExecutor(6) as ex:
    for n, st in ex.map(one, sorted(manifest.items())):
        if st != 'skip' and not st.startswith('rc=0 bsp=True'): print(n, st, flush=True)
print('done', len(manifest))
