#!/usr/bin/env python3
"""ws_mapimpact.py MAP [MAP...] - which overriding workshop pk3s of the old capture home (home/) touch what a
map draws: its BSP shader names, the images those shaders use in the stock scripts, and the dynamic assets
every take shows (weapons, players, items, effects). Writes review/checks/ws-mapimpact.json.
"""
import json, os, re, struct, sys, zipfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ws_overrides as W

DYN = ("models/weapons", "models/weaphits", "models/players", "models/powerups", "models/ammo", "models/gibs",
       "models/flags", "models/misc", "sprites/", "gfx/", "textures/sfx", "textures/effects", "dlc_gibs", "fullbright",
       "sound/", "scripts/ql.shader", "scripts/gfx.shader", "scripts/sfx.shader")


def stock_shader_images():
    """stock shader name -> set of normalised image paths used in its stages"""
    out = {}
    for p in W.STOCK:
        with zipfile.ZipFile(p) as z:
            for n in z.namelist():
                if n.lower().startswith("scripts/") and n.lower().endswith(".shader"):
                    txt = re.sub(r"//[^\n]*", "", z.read(n).decode("latin-1"))
                    depth, tok, cur = 0, "", None
                    for m in re.finditer(r"\{|\}|[^\s{}]+", txt):
                        s = m.group(0)
                        if s == "{":
                            if depth == 0 and tok:
                                cur = tok.lower().replace("\\", "/"); out.setdefault(cur, set())
                            depth += 1
                        elif s == "}":
                            depth = max(0, depth - 1)
                        else:
                            if depth == 0:
                                tok = s
                            elif cur and "/" in s and not s.startswith("$"):
                                out[cur].add(W.norm(s))
    return out


def bsp_shaders(mapname, homes):
    for b in homes:
        for f in sorted(os.listdir(b), reverse=True):
            if not f.endswith(".pk3"):
                continue
            try:
                z = zipfile.ZipFile(os.path.join(b, f))
            except Exception:
                continue
            for n in z.namelist():
                if n.lower() == "maps/%s.bsp" % mapname:
                    d = z.read(n)
                    off, ln = struct.unpack_from("<ii", d, 8 + 8 * 1)
                    return f, {d[off + i:off + i + 64].split(b"\0")[0].decode("latin-1").lower()
                               for i in range(0, ln, 72)}
    return None, set()


def main():
    maps = sys.argv[1:]
    old = os.path.join(W.ROOT, "home/baseq3")
    gamedir = os.path.dirname(W.STOCK[1])
    homes = [old, gamedir, os.path.dirname(W.STOCK[0])]
    bad = W.offenders(old)
    cache = W._load_cache()
    simg = stock_shader_images()
    res = {"dynamic": {}, "maps": {}}
    full = {f: W._contents(os.path.join(old, f), cache, "pk3") for f in bad if not bad[f][0].startswith("unreadable")}
    for f, c in full.items():
        dyn = sorted(x for x in set(c["files"]) | set(c["shaders"]) if x.startswith(DYN))
        if dyn:
            res["dynamic"][f] = dyn[:12] + (["... %d more" % (len(dyn) - 12)] if len(dyn) > 12 else [])
    for m in maps:
        src, sh = bsp_shaders(m, homes)
        used = set(sh)
        for s in sh:
            used |= simg.get(s, set())
        hits = {}
        for f, c in full.items():
            h = sorted(used & (set(c["files"]) | set(c["shaders"])))
            if h:
                hits[f] = h[:10] + (["... %d more" % (len(h) - 10)] if len(h) > 10 else [])
        res["maps"][m] = {"bsp": src, "shaders": len(sh), "overridden_by": hits}
        print(f"{m:16s} bsp={src} shaders={len(sh)} packs={len(hits)}")
        for f, h in hits.items():
            print(f"   {f:50s} {h[:4]}")
    print("dynamic-asset packs:", len(res["dynamic"]))
    for f, h in res["dynamic"].items():
        print(f"   {f:50s} {h[:5]}")
    json.dump(res, open(os.path.join(W.ROOT, "review/checks/ws-mapimpact.json"), "w"), indent=1)


if __name__ == "__main__":
    main()
