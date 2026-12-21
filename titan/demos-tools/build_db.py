#!/usr/bin/env python3
"""Step 3: load index/*.jsonl + index/meta into index/new.sqlite with demodb.py's schema and reader."""
import json, os, sqlite3, sys
sys.path.insert(0, '/mnt/4TB/ioquakelive-videos/tools')
import demodb
IDX = '/home/j0n3/showcase/scout/demos/index'
DB = IDX + '/new.sqlite'
if os.path.exists(DB): os.remove(DB)
db = sqlite3.connect(DB); db.executescript(demodb.SCHEMA)
man = json.load(open(IDX + '/manifest.json'))
for name, src in sorted(man.items()):
    if not src.lower().endswith('.dm_91'): continue
    mp, jp = os.path.join(IDX, 'meta', name + '.json'), os.path.join(IDX, name + '.jsonl')
    if not os.path.exists(mp): continue
    m = json.load(open(mp))
    dp = m.get('demo_player') if isinstance(m.get('demo_player'), dict) else {}
    cur = db.execute("INSERT INTO demos(demo,file,source_path,date,time,map,gametype,hostname,duration_s,demo_player,player_name,result,"
                     "score_red,score_blue,starts_mid_match,udt_cut,truncated,status,jsonl_mtime,meta) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)",
                     (name, m.get('file'), src, m.get('date'), m.get('time'), m.get('map'), m.get('gametype'), m.get('hostname'),
                      m.get('duration_s'), dp.get('clientnum'), dp.get('name'), m.get('result'), m.get('score_red'), m.get('score_blue'),
                      int(bool(m.get('starts_mid_match'))), 0, int(bool(m.get('truncated'))), m.get('status'),
                      os.path.getmtime(jp) if os.path.exists(jp) else 0,
                      json.dumps({k: v for k, v in m.items() if k not in ('chat', 'obituaries', 'score_changes')})))
    if os.path.exists(jp):
        _, rows = demodb.read(jp)
        for tb, rs in rows.items():
            if rs: db.executemany(f"INSERT INTO {tb} VALUES({','.join('?' * (len(rs[0]) + 1))})", [(cur.lastrowid, *r) for r in rs])
db.commit(); db.executescript(demodb.INDEXES); db.commit()
for tb in ('demos',) + demodb.TABLES: print(tb, db.execute(f'select count(*) from {tb}').fetchone()[0])
