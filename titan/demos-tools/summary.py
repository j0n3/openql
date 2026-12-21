#!/usr/bin/env python3
"""Step 7: demos-summary.md from demos.json."""
import collections, json, os, sqlite3
R = '/home/j0n3/showcase/review'
SC = '/home/j0n3/showcase/scout/demos'
d = json.load(open(R + '/demos.json'))
MAPS = json.load(open(SC + '/maps.json'))
cands = json.load(open(SC + '/moments_all.json'))
demos, moments = d['demos'], d['moments']
L = ['# Demo inventory and showcase moments', '', 'Generated %s. Data: `/home/j0n3/showcase/review/demos.json`.' % d['generated'], '',
     '**Time base.** ' + d['time_base'], '']
src = collections.Counter(x['source'] for x in demos)
hours = collections.Counter()
for x in demos: hours[x['source']] += (x['length_s'] or 0) / 3600
L += ['## Totals', '', '%d unique demos (after resolving symlinks and deduping by name + size); %d parsed OK, %d broken (no valid snapshot), %d maps.' % (
    len(demos), sum(x['parse_status'] == 'ok' for x in demos), sum(x['parse_status'] != 'ok' for x in demos), len({x['map'] for x in demos if x['map']})), '',
    '| source | demos | hours | indexed by |', '|---|---:|---:|---|']
for s, n in src.most_common():
    ib = collections.Counter((x['indexed_by'] or 'none').split(' ')[0] for x in demos if x['source'] == s)
    L.append('| %s | %d | %.1f | %s |' % (s, n, hours[s], ', '.join('%s %d' % kv for kv in ib.most_common())))
L += ['', 'Sources: `steam-live-play` = Steam QL demos folder; `steam-live-play-archive` = `/mnt/4TB/q3 demos` (older Steam play backups, '
      'incl. lolo\'s party 2022) and the old Windows Steam backup in /mnt/4TB/backup old win; `...-udt-cut` = UDT cuts; `broadcaster` = '
      '`~/.local/share/openql-recorder/home/baseq3/demos` plus the TV session recordings in ~/Vídeos/OpenQL; '
      '`broadcaster-test` = recorder test runs under /var/tmp; `test` = work / work-archive / build / worktree / /var/tmp game homes; '
      '`openql-client-play` = live games recorded with the OpenQL fork client (openql / ioquakelive build dirs); `defrag-runs-archive` = QL df_mod runs in '
      '/mnt/4TB/backup old win (no frags); `other` = Telegram downloads and stray copies. 174 Quake 3 Defrag *.dm_68 files in /mnt/4TB/backup old win were found and '
      'left out (not dm_91).', '']
gt = collections.Counter(x['gametype'] for x in demos)
L += ['Per gametype: ' + ', '.join('%s %d' % kv for kv in gt.most_common()), '']
mc = collections.Counter(x['map'] or '?' for x in demos)
L += ['### Per map (%d maps; * = map not available locally, L = BSP has lava content)' % len(mc), '']
L.append(', '.join('%s%s%s %d' % (m, '' if MAPS.get(m, {}).get('available') else '*', ' L' if MAPS.get(m, {}).get('lava') else '', n) for m, n in mc.most_common()))
L += ['', '## Top 25 moments', '', 'Full list (%d, ranked) in demos.json `moments`. `time_s` = seekdemo position of the kill; start the shot ~3 s earlier (`seek_s`).' % len(moments), '',
      '| # | demo | time_s | kind | what | map | score |', '|---:|---|---:|---|---|---|---:|']
for m in moments[:25]:
    L.append('| %d | %s | %.2f | %s%s | %s | %s | %.1f |' % (m['rank'], os.path.basename(m['demo']), m['time_s'], m['kind'],
             (' (+%s)' % ', '.join(m['also'])) if m['also'] else '', m['what'].replace('|', '/'), m['map'], m['score']))
kc = collections.Counter(c['kind'] for c in cands)
db = sqlite3.connect('file:/mnt/500ssd/ioquakelive/db/demos.sqlite?mode=ro', uri=True)
lava = collections.Counter()
for dbp in ('/mnt/500ssd/ioquakelive/db/demos.sqlite', SC + '/index/new.sqlite'):
    for mp, n in sqlite3.connect('file:%s?mode=ro' % dbp, uri=True).execute(
            'select lower(d.map), count(*) from kills k join demos d on d.id=k.demo_id where k.mod=16 group by 1'):
        lava[mp] += n
lavamaps = sorted(m for m, v in MAPS.items() if v.get('lava'))
L += ['', '## Candidates found (before ranking)', '', ', '.join('%s %d' % kv for kv in kc.most_common()), '',
      '## Notes and gaps', '',
      '- **Ranking** is a round robin over kinds so the list mixes shot types; see `scoring` in demos.json. Raw scores follow tools/ed_hlscore.py, '
      'so they are comparable with the game\'s `ed hl` list for midairs, long rails and multikills.',
      '- **Multikill** here = one player\'s weapon frags with at most 3 s between consecutive frags (so a chain can span more than 3 s); '
      'ed_highlights.py uses 3+ frags within 10 s.',
      '- **Lava**: lava deaths (MOD_LAVA) recorded on: ' + ', '.join('%s %d' % kv for kv in lava.most_common()) + '. '
      'Maps whose BSP has lava-content shaders: ' + ', '.join(lavamaps) + '. Maps in that list without a recorded lava death '
      '(e.g. hellsgate, bloodrun) give no "near lava" signal: the lava proximity test uses lava death positions as the lava location. '
      'A lava death is never credited to a player (the game attributes it to the world); the "hit before" note only says a weapon hit landed on the victim shortly before.',
      '- **Water / slime**: only %d water and %d slime deaths in all demos; no "kill in water" detection (the index has no per-position contents).' % (
          db.execute('select count(*) from kills where mod=14').fetchone()[0], db.execute('select count(*) from kills where mod=15').fetchone()[0]),
      '- **Gibs**: not detectable; the index has obituaries and damage hits but no gib event or victim health. Direct rockets and multi-frags are the closest proxies.',
      '- **Dark corridors**: unknown; nothing in the index or BSP check measures light levels per area.',
      '- **POV**: index_raw demos are mostly j0n3\'s own play, so the demo player is the POV when alive. For moments where neither attacker nor victim is the demo player '
      '(and for every broadcaster/scout demo) the POV was checked against the JSONL kill records\' `pov` field; `pov_involved` is true when POV = attacker or victim.',
      '- **Duplicates**: UDT cuts whose full demo is also indexed are skipped for moments (still listed as demos); duplicated copies (same name + size) count once.',
      '- **Broadcaster highlight data**: none stored next to the recordings (no highlight/ranking files in ~/.local/share/openql-recorder; recorder.log has no highlight entries). '
      'openql-broadcast has a highlight analyser (`apps.highlights`, docs/highlights.md) built on the same demoparse index; it was not run.',
      '- **Broken demos**: %d (status error, mostly "no valid snapshot" from aborted recordings), listed with `parse_status: error`.' % sum(x['parse_status'] != 'ok' for x in demos),
      '- **Map availability**: %d of %d maps used by demos have a BSP in Steam pak00/baseq3 pk3s, workshop pk3s or the game-home pk3s; demos on the others are listed with `map_available: false` and moments on them are scored x0.75 (none reached the ranked list).' % (
          sum(v['available'] for v in MAPS.values()), len(MAPS)),
      '- Scout index (parsed here, not in index_raw): `/home/j0n3/showcase/scout/demos/index/` (JSONL + meta + new.sqlite, 532 demos). Scripts: `/home/j0n3/showcase/scout/demos/tools/`.']
open(R + '/demos-summary.md', 'w').write('\n'.join(L) + '\n')
print('ok')
