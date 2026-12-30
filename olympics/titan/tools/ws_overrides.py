#!/usr/bin/env python3
"""ws_overrides.py - which pk3s in a capture home override stock content (QL pak00 or the build's pak01):
same file path (any image extension) or same shader name. maps/ and levelshots/ entries are ignored.

  ws_overrides.py [BASEQ3]      report (default: the current capture home), writes review/checks/ws-overrides-<home>.json
  import ws_overrides; ws_overrides.offenders(baseq3)   -> {pk3: [examples]}  (used by shoot.py's guard)

Results are cached per pk3 (name, size, mtime) and for the stock paks in tmp/ws-overrides-cache.json,
so the guard costs well under a second per launch once warm.
"""
import json, os, re, sys, zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
STOCK = ["/home/j0n3/.steam/steam/steamapps/common/Quake Live/baseq3/pak00.pk3",
         "/home/j0n3/showcase/build-oly/build/showcase/release-linux-x86_64/baseq3/pak01.pk3",
         "/home/j0n3/showcase/build-oly/build/showcase/release-linux-x86_64/baseq3/iobin.pk3"]
CACHE = os.path.join(ROOT, "tmp", "ws-overrides-cache.json")
IMG = (".tga", ".jpg", ".jpeg", ".png")


def norm(n):
    n = n.lower().replace("\\", "/")
    b, e = os.path.splitext(n)
    return b if e in IMG else n


def shader_names(z):
    names = set()
    for n in z.namelist():
        if n.lower().startswith("scripts/") and n.lower().endswith(".shader"):
            txt = re.sub(r"//[^\n]*", "", z.read(n).decode("latin-1"))
            depth, tok = 0, ""
            for m in re.finditer(r"\{|\}|[^\s{}]+", txt):
                s = m.group(0)
                if s == "{":
                    if depth == 0 and tok:
                        names.add(tok.lower().replace("\\", "/"))
                    depth += 1
                elif s == "}":
                    depth = max(0, depth - 1)
                elif depth == 0:
                    tok = s
    return names


def _key(p):
    st = os.stat(p)
    return "%s|%d|%d" % (os.path.realpath(p), st.st_size, int(st.st_mtime))


def _load_cache():
    try:
        return json.load(open(CACHE))
    except (OSError, ValueError):
        return {"stock": {}, "pk3": {}}


def _contents(p, cache, section):
    k = _key(p)
    if k not in cache[section]:
        with zipfile.ZipFile(p) as z:
            files = sorted({norm(n) for n in z.namelist() if not n.endswith("/")
                            and not norm(n).startswith(("maps/", "levelshots/"))})
            cache[section][k] = {"files": files, "shaders": sorted(shader_names(z))}
    return cache[section][k]


def offenders(baseq3, own_prefix="zz_showcase_"):
    """pk3s in baseq3 (not the build's own and not our own zz_showcase_* restores) that override stock content."""
    cache = _load_cache()
    sf, ss = set(), set()
    for p in STOCK:
        if os.path.exists(p):
            c = _contents(p, cache, "stock")
            sf |= set(c["files"])
            ss |= set(c["shaders"])
    bad = {}
    for f in sorted(os.listdir(baseq3)):
        if not f.lower().endswith(".pk3") or f.startswith(own_prefix):
            continue
        p = os.path.join(baseq3, f)
        if os.path.islink(p) and not os.path.exists(p):
            # dangling link: its workshop item left Steam's folder (20 items on 2026-12-21). The engine
            # cannot open it, so it loads nothing and overrides nothing
            continue
        try:
            c = _contents(p, cache, "pk3")
        except (zipfile.BadZipFile, OSError) as e:
            bad[f] = ["unreadable: %s" % e]
            continue
        hit = sorted(set(c["files"]) & sf)[:6] + sorted(set(c["shaders"]) & ss)[:6]
        if hit:
            bad[f] = hit
    os.makedirs(os.path.dirname(CACHE), exist_ok=True)
    tmp = CACHE + ".tmp%d" % os.getpid()
    json.dump(cache, open(tmp, "w"))
    os.replace(tmp, CACHE)
    return bad


def main():
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    if len(sys.argv) > 1:
        baseq3 = sys.argv[1]
    else:
        import shoot  # noqa: E402
        baseq3 = shoot.BASEQ3
    bad = offenders(baseq3)
    name = os.path.basename(os.path.dirname(os.path.abspath(baseq3)))     # home | home-clean
    json.dump(bad, open(os.path.join(ROOT, "review/checks/ws-overrides-%s.json" % name), "w"), indent=1)
    for f, ex in bad.items():
        print(f"{f:55s} {ex[:4]}")
    n = len([f for f in os.listdir(baseq3) if f.lower().endswith(".pk3")])
    print(f"{len(bad)} of {n} pk3s in {baseq3} override stock content")


if __name__ == "__main__":
    main()
