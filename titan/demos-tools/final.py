#!/usr/bin/env python3
"""Step 6: demos.json + demos-summary.md in /home/j0n3/showcase/review/."""
import collections, datetime, json, os, re, sys
SC = '/home/j0n3/showcase/scout/demos'
OUT = '/home/j0n3/showcase/review'
inv = json.load(open(SC + '/inventory.json'))
MAPS = json.load(open(SC + '/maps.json'))
man = json.load(open(SC + '/index/manifest.json'))
scout_meta = {}
for name, p in man.items():
    mp = os.path.join(SC, 'index/meta', name + '.json')
    if os.path.exists(mp): scout_meta[p] = (name, json.load(open(mp)))

def source(d):
    p = d['path']
    if d['source'] == 'steam': return 'steam-live-play'
    if d['source'] == 'steam-archive':
        return 'steam-live-play-archive-udt-cut' if '_CUT_' in p else 'steam-live-play-archive'
    if d['source'] == 'broadcaster': return 'broadcaster'
    if d['source'] == 'broadcaster-test': return 'broadcaster-test'
    if d['source'] == 'defrag': return 'defrag-runs-archive'
    if d['source'] == 'other': return 'other'
    if re.match(r'/home/j0n3/src/j0n3/(openql|ioquakelive)/build/', p) and re.match(r'[A-Za-z]+-.*\d{4}_\d\d_\d\d-\d\d_\d\d_\d\d\.dm_91$', os.path.basename(p)):
        return 'openql-client-play'
    if '/work-archive/' in p or '/ioquakelive/work/' in p or '/build/' in p or '/.t3/worktrees/' in p or p.startswith('/var/tmp/'):
        return 'test'
    return 'other'

demos = []
for d in sorted(inv['demos'], key=lambda d: d['path']):
    ix = d['indexed']
    row = dict(path=d['path'], source=source(d), size_bytes=d['size_bytes'])
    if ix:
        mp, gt = (ix['map'] or '').lower(), ix['gametype']
        length = ix['duration_s']; span = (ix['ste'] - ix['sts']) / 1000 if ix.get('ste') is not None else None
        row.update(indexed_by='index_raw (demos.sqlite: %s)' % ix['demo'], parse_status=ix.get('status') or 'ok')
    elif d['path'] in scout_meta:
        name, m = scout_meta[d['path']]
        mp, gt = (m.get('map') or '').lower(), m.get('gametype')
        length = m.get('duration_s'); span = (m['server_time_end'] - m['server_time_start']) / 1000 if m.get('server_time_end') else None
        row.update(indexed_by='scout (/home/j0n3/showcase/scout/demos/index/%s.jsonl)' % name, parse_status=m.get('status'))
        if m.get('status') != 'ok': row['parse_error'] = m.get('error')
    else:
        mp, gt, length, span = None, None, None, None
        row.update(indexed_by=None, parse_status='not parsed')
    if not gt:
        g = re.match(r'([A-Za-z]+)-', os.path.basename(d['path'])); gt = g.group(1).upper() if g else None
    row.update(gametype=gt, map=mp, length_s=round(length, 2) if length is not None else None,
               server_time_span_s=round(span, 2) if span is not None else None,
               map_available=bool(MAPS.get(mp or '', {}).get('available')))
    if len(d['copies']) > 1: row['other_copies'] = [p for p in d['copies'] if p != d['path']]
    demos.append(row)

# ---- moments
cands = json.load(open(SC + '/moments_all.json'))
srcmap = {r['path']: r['source'] for r in demos}
# verify POV for index_raw candidates whose attacker/victim is not the demo player, from the JSONL kill records
need = collections.defaultdict(set)
by = collections.defaultdict(list)
for c in cands: by[c['kind']].append(c)
for k in by: by[k].sort(key=lambda c: (-c['score'], c['demo'], c['t']))
for k, v in by.items():
    for c in v[:250]:
        if c['src'] == 'index_raw' and c['involvement'] == 0.6 and c['kind'] != 'lava_death': need[c['demo_name']].add(c['t'])
povs = {}
for name in need:
    p = '/mnt/4TB/ioquakelive-videos/index_raw/%s.jsonl' % name
    d = {}
    with open(p, encoding='utf-8') as f:
        for l in f:
            if l.startswith('{"e":"kill"'):
                r = json.loads(l); d[(round(r['t'] / 1000, 3), r['attacker'], r['target'])] = r.get('pov')
    povs[name] = d
for v in by.values():
    for c in v:
        if c['demo_name'] in povs and c['involvement'] == 0.6 and c['src'] == 'index_raw':
            pov = povs[c['demo_name']].get((c['t'], c['attacker'], c['target']))
            if pov == c['attacker']:
                c['score'] = round(c['score'] / 0.6, 1); c['involvement'] = 1.0
                c['why'] = c['why'].replace('not the demo player (POV unverified)', 'POV follows the attacker (checked in JSONL)')
            elif pov is not None:
                c['why'] = c['why'].replace('not the demo player (POV unverified)', 'third person: POV on client %s (checked in JSONL)' % pov)
for k in by: by[k].sort(key=lambda c: (-c['score'], c['demo'], c['t']))

ORDER = ['midair', 'multikill', 'midair', 'multikill', 'longrail', 'rocket_direct', 'lava_death', 'kill_near_lava']
PER_DEMO, PER_MAP_KIND, TOTAL = 2, 4, 120
picked, per_demo, per_mk = [], collections.Counter(), collections.Counter()
ptr = collections.Counter()

def overlaps(c):
    for p in picked:
        if p['demo'] == c['demo'] and abs(p['time_s'] - c['t']) <= 5: return p
    return None

while len(picked) < TOTAL and any(ptr[k] < len(by[k]) for k in set(ORDER)):
    for k in ORDER:
        while ptr[k] < len(by[k]):
            c = by[k][ptr[k]]; ptr[k] += 1
            if c['score'] <= 0: continue
            o = overlaps(c)
            if o:
                if c['kind'] not in o['also']: o['also'].append(c['kind']); o['why'] += ' | also %s: %s' % (c['kind'], c['what'])
                continue
            if per_demo[c['demo']] >= PER_DEMO or per_mk[(c['map'], k)] >= PER_MAP_KIND: continue
            per_demo[c['demo']] += 1; per_mk[(c['map'], k)] += 1
            picked.append(dict(rank=len(picked) + 1, demo=c['demo'], time_s=round(c['t'], 3), seek_s=round(max(c['t'] - 3, 0), 1),
                               kind=k, what=c['what'], map=c['map'], gametype=c['gametype'], score=c['score'],
                               why=c['why'], also=[], source=srcmap.get(c['demo']),
                               map_available=bool(MAPS.get(c['map'], {}).get('available')),
                               pov_involved=c['involvement'] >= 0.8, near_lava=c['near_lava']))
            break
        if len(picked) >= TOTAL: break

doc = dict(
    generated=datetime.datetime.now().astimezone().isoformat(timespec='seconds'),
    time_base=("moments[].time_s is the kill/event time in seconds from the demo start on the seekdemo / cl_demoPos timeline: "
               "the index's `t` field (index_raw/*.jsonl and scout index/*.jsonl `t` = demo position in ms, divided by 1000; "
               "demos.sqlite stores the same value already in seconds). seek_s = time_s - 3 (lead-in, like ed_seekLead). "
               "demos[].length_s = demoparse duration_s = length of that same timeline (sum of stretches); it equals "
               "server_time_end - server_time_start (server_time_span_s) for single-stretch demos. File mtime is not used."),
    sources_scanned=['~/.local/share/Steam/steamapps/common/Quake Live/*/baseq3/demos', '~/.local/share/openql-recorder (broadcaster)',
                     '/mnt/4TB/q3 demos', '/mnt/4TB/ioquakelive-videos', '/mnt/500ssd/ioquakelive', '/home/j0n3/src/j0n3/ioquakelive/build',
                     '/home/j0n3/src/j0n3/openql/build', '/var/tmp/openql-*', '~/.t3/worktrees', '/home/j0n3/src/j0n3/openql-broadcast',
                     '/home/j0n3/showcase', '~/.local/share/openql*', '/tmp', '/home/j0n3/Vídeos', '/home/j0n3/src/j0n3/openql-wt-intro',
                     'TelegramDesktop temp_data', '/mnt/4TB/backup old win', 'find over all of /home/j0n3, /mnt/4TB, /mnt/500ssd, /mnt/SSDWin, /mnt/WindowsData (no other dm_91 locations)'],
    dedupe='symlinks resolved (realpath), then same file name + same size = one demo; canonical path picked by source priority '
           'steam > steam archive > broadcaster > broadcaster-test > test',
    scoring=dict(
        base='tools/ed_hlscore.py formulas: midair 40+height/20(<=30)+rocket travel/100(<=20)+10 direct; longrail 30+(len-1500)/62.5(<=40); '
             'multikill 25+15*(n-2)-span s; rocket_direct (own, ground victim, travel>=300u) 15+travel/100(<=25); lava_death 30 if a weapon hit '
             'landed on the victim in the 3 s before, else 15; kill_near_lava 20',
        multipliers='x1.0 POV is the attacker, x0.8 POV is the victim, x0.6 otherwise/unknown; +10 if the victim was within 320 u (|dz|<=200) '
                    'of a lava death recorded on the same map; x0.75 if the map BSP is not available locally',
        ranking='round robin over kinds (midair, multikill, midair, multikill, longrail, rocket_direct, lava_death, kill_near_lava), each kind '
                'best score first; at most 2 moments per demo and 4 per (map, kind); candidates within 5 s of a picked moment in the same demo '
                'are merged into it (`also`)'),
    totals=dict(demos=len(demos), candidates=len(cands)),
    demos=demos, moments=picked)
os.makedirs(OUT, exist_ok=True)
json.dump(doc, open(OUT + '/demos.json', 'w'), indent=1, ensure_ascii=False)
print(len(demos), 'demos', len(picked), 'moments')
