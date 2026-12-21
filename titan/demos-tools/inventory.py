#!/usr/bin/env python3
"""Step 1: dedupe the found demo paths and join them with the existing index (demos.sqlite).
Input: NUL-separated path list (argv[1]). Output: inventory.json (argv[2])."""
import json, os, sqlite3, sys, collections
allpaths = [p for p in open(sys.argv[1], 'rb').read().decode('utf-8', 'surrogateescape').split('\0') if p]
paths = [p for p in allpaths if p.lower().endswith('.dm_91')]
print('non-dm_91 demo files skipped:', collections.Counter(p.rsplit('.', 1)[-1] for p in allpaths if p not in set(paths)))
STEAM = '/home/j0n3/.local/share/Steam/steamapps/common/Quake Live/'
REC = '/home/j0n3/.local/share/openql-recorder/'

def source(p):
    if p.startswith(STEAM): return 'steam'
    if p.startswith('/mnt/4TB/q3 demos/'): return 'steam-archive'
    if p.startswith('/mnt/4TB/backup old win/'): return 'defrag' if '/df_mod/' in p else 'steam-archive'
    if p.startswith('/home/j0n3/Vídeos/OpenQL/'): return 'broadcaster'
    if '/TelegramDesktop/' in p: return 'other'
    if p.startswith(REC): return 'broadcaster'
    if '/openql-public-recorder' in p or '/openql-session-' in p and ('/botrec' in p or '/rectest' in p): return 'broadcaster-test'
    return 'test'
PRIO = {'steam': 0, 'steam-archive': 1, 'broadcaster': 2, 'broadcaster-test': 3, 'defrag': 4, 'other': 5, 'test': 6}

real = {}
links = collections.defaultdict(list)
broken = []
for p in paths:
    if not os.path.exists(p): broken.append(p); continue
    r = os.path.realpath(p)
    links[r].append(p)
groups = {}
for r, ps in links.items():
    st = os.stat(r)
    key = (os.path.basename(r), st.st_size)
    groups.setdefault(key, []).append(r)

db = sqlite3.connect('file:/mnt/500ssd/ioquakelive/db/demos.sqlite?mode=ro', uri=True)
bysrc, byfile = {}, collections.defaultdict(list)
for demo, f, sp, mp, gt, dur, meta in db.execute('select demo,file,source_path,map,gametype,duration_s,meta from demos'):
    m = json.loads(meta) if meta else {}
    row = dict(demo=demo, map=mp, gametype=gt, duration_s=dur, sts=m.get('server_time_start'), ste=m.get('server_time_end'),
               gamestates=m.get('gamestates'), status=m.get('status'))
    if sp: bysrc[os.path.realpath(sp)] = row
    byfile[f].append((sp, row))

out = []
for (name, size), reals in groups.items():
    reals.sort(key=lambda r: (PRIO[source(r)], r))
    canon = reals[0]
    allp = sorted(set(sum((links[r] for r in reals), [])) | set(reals))
    idx = None
    for r in reals:
        if r in bysrc: idx = bysrc[r]; break
    if idx is None:
        for sp, row in byfile.get(name, []):
            if sp and os.path.exists(sp) and os.path.getsize(sp) == size: idx = row; break
    out.append(dict(path=canon, size_bytes=size, source=source(canon), copies=allp, indexed=idx))
json.dump(dict(broken=broken, demos=out), open(sys.argv[2], 'w'), indent=0)
c = collections.Counter((d['source'], d['indexed'] is not None) for d in out)
print(len(paths), 'paths', len(links), 'real files', len(out), 'unique', len(broken), 'broken links')
for k, v in sorted(c.items()): print(v, k)
