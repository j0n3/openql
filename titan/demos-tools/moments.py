#!/usr/bin/env python3
"""Step 5: candidate moments from demos.sqlite (index_raw) and index/new.sqlite (this scout's parse).
Writes moments_all.json (every candidate, scored). Times are kill times in demo seconds (index t / 1000)."""
import bisect, json, math, os, re, sqlite3, sys, collections
sys.path.insert(0, '/mnt/4TB/ioquakelive-videos/tools')
import ed_hlscore as hls
import ed_highlights as edh

SC = '/home/j0n3/showcase/scout/demos'
MAPS = json.load(open(SC + '/maps.json'))
INV = json.load(open(SC + '/inventory.json'))
canon = {}
for d in INV['demos']:
    for p in d['copies'] + [d['path']]:
        canon[os.path.realpath(p)] = d['path']
WEAPON_MODS = set(range(1, 14)) | {23, 24, 25, 26, 31, 32, 33}
MODN = {1: 'shotgun', 2: 'gauntlet', 3: 'machinegun', 4: 'grenade', 5: 'grenade splash', 6: 'rocket (direct)',
        7: 'rocket splash', 8: 'plasma', 9: 'plasma splash', 10: 'railgun', 11: 'lightning gun', 12: 'BFG', 13: 'BFG splash',
        16: 'lava', 23: 'nailgun', 24: 'chaingun', 25: 'proximity mine', 26: 'kamikaze', 31: 'lightning discharge',
        32: 'heavy machinegun', 33: 'railgun (headshot)'}
WNAME = {1: 'gauntlet', 2: 'machinegun', 3: 'shotgun', 4: 'grenade', 5: 'rocket', 6: 'lightning', 7: 'railgun', 8: 'plasma',
         9: 'BFG', 11: 'nailgun', 12: 'proxmine', 13: 'chaingun', 14: 'HMG'}
MULTI_GAP = 3.0
LAVA_R, LAVA_DZ = 320.0, 200.0


class Args:  # what ed_highlights.Finder reads
    anyone, map, demo, since, until, top, flick_scan = True, None, None, None, None, 400, 0


def kill_povs(jsonl):
    """{round(t,3): {(attacker,target): pov}} from the JSONL kill records (pov = followed client at that snapshot)."""
    out = {}
    try:
        with open(jsonl, encoding='utf-8') as f:
            for l in f:
                if l.startswith('{"e":"kill"'):
                    r = json.loads(l)
                    out[(round(r['t'] / 1000, 3), r['attacker'], r['target'])] = r.get('pov')
    except OSError:
        pass
    return out


def main():
    cands = []
    lava_spots = collections.defaultdict(list)
    sources = [('index_raw', '/mnt/500ssd/ioquakelive/db/demos.sqlite', '/mnt/4TB/ioquakelive-videos/index_raw'),
               ('scout', SC + '/index/new.sqlite', SC + '/index')]
    dbs = []
    for tag, dbp, jdir in sources:
        db = sqlite3.connect('file:%s?mode=ro' % dbp, uri=True)
        for x, y, z, mp in db.execute('select k.x,k.y,k.z,lower(d.map) from kills k join demos d on d.id=k.demo_id where k.mod=16'):
            if x is not None: lava_spots[mp].append((x, y, z))
        dbs.append((tag, db, jdir))
    names_all = set()
    seen_canon = set()
    for tag, db, jdir in dbs:
        demos = {}
        allnames = {r[0] for r in db.execute('select demo from demos')}
        for did, demo, sp, mp, gt, dp, cut, st in db.execute('select id,demo,source_path,map,gametype,demo_player,udt_cut,status from demos'):
            if st != 'ok' and st is not None: continue
            c = canon.get(os.path.realpath(sp)) if sp else None
            if c is None or c in seen_canon: continue          # not on disk any more / duplicate copy
            if cut and '_CUT_' in demo and demo.split('_CUT_')[0] in allnames: continue  # cut of a demo we have whole
            seen_canon.add(c)
            demos[did] = dict(id=did, demo=demo, path=c, map=(mp or '').lower(), gt=gt, player=dp, src=tag, jsonl=os.path.join(jdir, demo + '.jsonl'))
        f = edh.Finder(db, Args())
        db.execute('delete from sel'); db.executemany('insert into sel values (?)', [(i,) for i in demos])
        # Finder.demos holds every demo; restrict to ours
        nm = lambda did, c, t: f.name(did, c, t) if c is not None and 0 <= c < 64 else 'world'
        povcache = {}

        def involvement(did, t, att, tgt):
            d = demos[did]
            if d['src'] == 'scout':
                if did not in povcache: povcache[did] = kill_povs(d['jsonl'])
                pov = povcache[did].get((round(t, 3), att, tgt))
                if pov is None: return 0.6, 'POV unknown'
            else:
                pov = d['player']
            if pov == att: return 1.0, 'POV is the attacker'
            if pov == tgt: return 0.8, 'POV is the victim'
            return 0.6, 'third person (POV on someone else)' if d['src'] == 'scout' else 'not the demo player (POV unverified)'

        def near_lava(mp, x, y, z):
            if x is None: return None
            best = None
            for (a, b, c) in lava_spots.get(mp, ()):
                if abs(z - c) <= LAVA_DZ:
                    dd = math.hypot(x - a, y - b)
                    if dd <= LAVA_R and (best is None or dd < best): best = dd
            return best

        def add(did, t, kind, score_full, what, why, att, tgt, x=None, y=None, z=None, mod=None):
            d = demos[did]
            inv, invw = involvement(did, t, att, tgt)
            nl = near_lava(d['map'], x, y, z) if kind != 'lava_death' else None
            sc = score_full * inv + (10 if nl is not None else 0)
            if not MAPS.get(d['map'], {}).get('available'): sc *= 0.75
            cands.append(dict(did=did, demo=d['path'], demo_name=d['demo'], src=d['src'], t=round(t, 3), kind=kind, map=d['map'],
                              gametype=d['gt'], score=round(sc, 1), what=what, why=why + '; ' + invw +
                              ('; victim within %d u of a recorded lava death spot' % nl if nl is not None else ''),
                              attacker=att, target=tgt, involvement=inv, near_lava=nl is not None))

        ids = list(demos)
        q = lambda sql, *p: db.execute(sql, p).fetchall()
        # all kills of our demos, grouped
        kills = collections.defaultdict(list)
        for did, t, att, tgt, mod, air, h, x, y, z in db.execute('select demo_id,t,attacker,target,mod,air,height,x,y,z from kills order by demo_id,t'):
            if did in demos: kills[did].append((t, att, tgt, mod, air, h, x, y, z))
        for did, ks in kills.items():
            # multikills: same attacker, consecutive weapon frags <= MULTI_GAP s apart
            by_att = collections.defaultdict(list)
            for k in ks:
                if k[3] in WEAPON_MODS and k[1] != k[2] and 0 <= k[1] < 64: by_att[k[1]].append(k)
            for att, aks in by_att.items():
                i = 0
                while i < len(aks):
                    j = i
                    while j + 1 < len(aks) and aks[j + 1][0] - aks[j][0] <= MULTI_GAP: j += 1
                    n = j - i + 1
                    if n >= 2:
                        grp = aks[i:j + 1]
                        span = grp[-1][0] - grp[0][0]
                        s = hls.multikill(n, span * 1000)
                        vict = ', '.join(nm(did, k[2], k[0]) for k in grp)
                        weap = '/'.join(sorted({MODN.get(k[3], str(k[3])) for k in grp}))
                        add(did, grp[0][0], 'multikill', s, '%s fragged %d in %.1f s (%s) with %s' % (nm(did, att, grp[0][0]), n, span, vict, weap),
                            '%d frags by one player, %.1f s from first to last' % (n, span), att, grp[0][2], *grp[-1][6:9])
                    i = j + 1
            for t, att, tgt, mod, air, h, x, y, z in ks:
                if mod == 16:
                    hits = q('select t,w from hits where demo_id=? and target=? and t between ? and ? order by t desc', did, tgt, t - 3.0, t)
                    pre = ('; %s hit on the victim %.1f s before' % (WNAME.get(hits[0][1], hits[0][1]), t - hits[0][0])) if hits else ''
                    add(did, t, 'lava_death', 30 if hits else 15, '%s died in lava%s' % (nm(did, tgt, t), pre),
                        'MOD_LAVA obituary' + (' after a weapon hit (likely knocked in)' if hits else ''), -1, tgt, x, y, z, mod)
                if att == tgt or not (0 <= att < 64) or mod not in WEAPON_MODS: continue
                if mod == 6 and air != 1:
                    add(did, t, 'rocket_direct', 0, '', '', att, tgt, x, y, z, mod)  # scored below (needs travel)
                elif mod not in (4, 6, 7) or air != 1:
                    nl = near_lava(demos[did]['map'], x, y, z)
                    if nl is not None and mod not in (10, 33):
                        add(did, t, 'kill_near_lava', 20, '%s fragged %s with %s next to lava' % (nm(did, att, t), nm(did, tgt, t), MODN.get(mod, mod)),
                            'frag beside a lava pit', att, tgt, x, y, z, mod)
        # rocket directs: travel only for candidates that are POV-involved (others are too many and unverifiable)
        keep = []
        for c in cands:
            if c['kind'] == 'rocket_direct' and c['what'] == '' and c['src'] == tag:
                did = c['did']
                if c['involvement'] < 1.0: continue
                tr = f.travel(did, c['t'], c['target'], c['attacker'], 6)
                s = 15 + min(tr, 2500) / 100 + (5 if c['near_lava'] else 0)
                c['score'] = round(s * (1 if MAPS.get(c['map'], {}).get('available') else 0.75) + (10 if c['near_lava'] else 0), 1)
                c['what'] = '%s rocket direct hit on %s, rocket travelled %d u' % (nm(did, c['attacker'], c['t']), nm(did, c['target'], c['t']), tr)
                c['why'] = 'direct rocket frag (not splash)' + c['why']
                c['travel'] = tr
                if tr < 300: continue
            keep.append(c)
        cands[:] = keep
        # midairs + long rails from ed_highlights (heights from BSP traces, rocket travel)
        byname = {d['demo']: i for i, d in demos.items()}
        mid = f.midair()
        for r in mid:
            did = byname[r['demo']]
            r['travel'] = r['travel'] if r['mine'] else f.travel(did, r['t'], r['victim'], r['attacker'], 6)
            full = hls.midair(r['height'], r['travel'], r['direct'], True)
            kx = q('select x,y,z,mod from kills where demo_id=? and abs(t-?)<0.001 and target=?', did, r['t'], r['victim'])
            xyz = kx[0][:3] if kx else (None, None, None)
            add(did, r['t'], 'midair', full, '%s %s mid-air on %s (victim %s u above floor%s)' % (
                nm(did, r['attacker'], r['t']), 'direct rocket' if r['direct'] else 'splash', r['label'], r['height'],
                (', rocket travelled %d u' % r['travel']) if r['travel'] else ''),
                'airborne victim, height %s' % r['height'], r['attacker'], r['victim'], *xyz)
        for r in f.longrail():
            did = byname[r['demo']]
            add(did, r['t'], 'longrail', hls.longrail(r['len'], True), '%s railed %s from %d u' % (nm(did, r['attacker'], r['t']), r['label'], r['len']),
                'rail frag over %d units' % r['len'], r['attacker'], r['victim'])
        print(tag, len(demos), 'demos;', collections.Counter(c['kind'] for c in cands if c['src'] == tag), flush=True)
    json.dump(cands, open(SC + '/moments_all.json', 'w'), indent=0)
    print(len(cands), 'candidates')


if __name__ == '__main__':
    main()
