#!/usr/bin/python3 -I
"""Showcase capture runner (Titan).

Renders every variant of a shot spec through the engine's own `video` capture
(code/client/cl_avi.c) at 2560x1440, 60 fps, into
    /home/j0n3/showcase/takes/<chapter>/<shot>/<variant>.mkv  + <variant>.json

  shoot.py render shots/<chapter>/<shot>.json [--variants a,b] [--suffix take2]
                  [--codec nvenc-lossless|nvenc-nl|ffv1|x264-lossless] [--size 2560x1440]
                  [--scout] [--force]
  shoot.py console <demo> <time> ["console command" ...]   # scouting: prints the answers
  shoot.py still   <spec.json> <variant> <t> [<t> ...]       # scouting: jpg stills into scout/

Spec (production.md), plus optional keys this runner understands:
  look        name of tools/looks/<look>.json (default "showcase-v0"; null = engine defaults)
  preroll     demo seconds played (and captured, then trimmed away) before `start`, so
              temporal effects (TAA, auto exposure, smoke) are warm on frame 0 (default 1.0)
  fps         default 60
  frames      exact frame count of the take (default: footage length / timescale * fps)
  size        [w, h] (default [2560, 1440])
  commands    extra console commands sent after the cvars, before the camera
  after_seek  console commands sent after the seek (state a seek resets, e.g. `broadcast split 3`)
  timed       [[t, "cmd"], ...]: commands at take time t (s from start, demo time / timescale), counted in
              captured frames with `wait` after `video` starts (one frame per engine frame while recording)

How cvars are applied: look + base_cvars + variant cvars all go on the command line
(+set, so latched cvars take effect at renderer start) AND are set again after the demo
loads (cgame cvars, map-load passes). latched: true -> one game launch per variant.
latched: false -> one launch, the demo is reloaded for every variant (cgame and map
state start fresh), and a latched cvar that differs between variants is an error.

Slow motion: game timescale with a 60 fps capture. In this build (b92d2f2,
cl_main.c CL_Frame) every `video` frame advances 1000 / cl_videoFrameRate * timescale
ms of demo time (fractional ms carried over), so `timescale 0.25` at 60 fps is a
smooth quarter speed with no retime. (The comment above that code in cl_main.c
still describes the older inverted behaviour; the code is what counts.)
"""
import argparse, fcntl, json, os, re, shlex, shutil, struct, subprocess, sys, termios, time

ROOT = "/home/j0n3/showcase/olympics"   # Olympics film: its own work area (old film tools untouched)
BUILD = os.environ.get("SHOWCASE_BUILD") or "/home/j0n3/showcase/build-oly"   # fork-build d99743d9: another worktree
GAME_DIR = os.environ.get("SHOWCASE_GAME_DIR") or os.path.join(BUILD, "build/showcase/release-linux-x86_64")
HOME = os.environ.get("SHOWCASE_HOME") or os.path.join(ROOT, "home")
BASEQ3 = os.path.join(HOME, "baseq3")
TOOLS = os.path.dirname(os.path.abspath(__file__))
GPU_LOCK = "/mnt/500ssd/ioquakelive/work/gpu-bench.lock"
TAKES = os.environ.get("SHOWCASE_TAKES", "/mnt/500ssd/showcase/olympics/takes")  # SSD with room; /home is the system disk
MIN_FREE_GB = 8.0  # never let captures fill a disk

CODECS = {
    # true lossless 4:2:0 (the engine hands over BT.709 limited-range I420)
    "nvenc-lossless": "-c:v hevc_nvenc -preset p7 -tune lossless -g 60",
    # master (visually transparent, for single-variant shots): constant QP 14. Measured on a lossless take:
    # mean |dY| 0.78, 2 % of pixels off by more than 2, none by more than 8; ~17 MB/s against ~97 lossless
    "nvenc-master": "-c:v hevc_nvenc -preset p7 -tune hq -rc constqp -qp 14 -bf 0 -g 60",
    "ffv1": "-c:v ffv1 -level 3 -g 1 -slices 24 -slicecrc 0 -threads 16",
    "x264-lossless": "-c:v libx264 -preset ultrafast -qp 0 -threads 16",
    # scouting only
    "x264-scout": "-c:v libx264 -preset veryfast -crf 20",
}
QUALITY = {"lossless": "nvenc-lossless", "master": "nvenc-master"}
DEFAULT_LOOK = "oly-ultra-clean"


def log(*a):
    print(time.strftime("%H:%M:%S"), *a, flush=True)


def free_gb(path=TAKES):
    st = os.statvfs(path)
    return st.f_bavail * st.f_frsize / 1e9


def build_commit():
    head = subprocess.run(["git", "-C", BUILD, "rev-parse", "HEAD"], capture_output=True, text=True).stdout.strip()
    dirty = subprocess.run(["git", "-C", BUILD, "status", "--porcelain", "--untracked-files=no"],
                           capture_output=True, text=True).stdout.strip()
    return {"commit": head, "dirty": dirty.splitlines() if dirty else []}


def load_look(name):
    if not name:
        return {}, {}
    p = os.path.join(TOOLS, "looks", name + ".json")
    d = json.load(open(p))
    return dict(d.get("latched", {})), dict(d.get("live", {}))


def resolve_demo(demo):
    """Name for the `demo` command: a path under home/baseq3/demos, without extension."""
    demos = os.path.join(BASEQ3, "demos")
    if os.path.isabs(demo):
        real = os.path.realpath(demo)
        for root in sorted(os.listdir(demos)):
            r = os.path.realpath(os.path.join(demos, root))
            if os.path.isdir(r) and real.startswith(r + os.sep):
                demo = os.path.join(root, os.path.relpath(real, r))
                break
        else:
            links = os.path.join(demos, "links")
            os.makedirs(links, exist_ok=True)
            name = os.path.basename(real)
            link = os.path.join(links, name)
            if not os.path.lexists(link):
                os.symlink(real, link)
            demo = os.path.join("links", name)
    if not os.path.exists(os.path.join(demos, demo)) and not os.path.exists(os.path.join(demos, demo + ".dm_91")):
        raise SystemExit("demo not found under %s: %s" % (demos, demo))
    return re.sub(r"\.dm_91$", "", demo)


class GpuLock:
    """The shared GPU lock other agents' benches use, so renders and benches never interleave."""

    def __init__(self, wait=1800):
        self.wait, self.f = wait, None

    def __enter__(self):
        if not os.path.isdir(os.path.dirname(GPU_LOCK)):
            return self
        self.f = open(GPU_LOCK, "a")
        # Block in the kernel instead of polling: a waiter is woken the moment the lock is
        # released, so back-to-back jobs of another agent no longer starve a queued one.
        import signal

        def _timeout(*_):
            raise TimeoutError

        old = signal.signal(signal.SIGALRM, _timeout)
        signal.alarm(int(self.wait))
        try:
            fcntl.flock(self.f, fcntl.LOCK_EX)
            return self
        except TimeoutError:
            raise SystemExit("GPU lock busy for %d s: %s" % (self.wait, GPU_LOCK))
        finally:
            signal.alarm(0)
            signal.signal(signal.SIGALRM, old)

    def __exit__(self, *a):
        if self.f:
            fcntl.flock(self.f, fcntl.LOCK_UN)
            self.f.close()


class Game:
    """One headless game, driven through a fifo on stdin; console output in a log."""

    def __init__(self, tag, size=(2560, 1440)):
        self.tag = tag
        self.size = size
        os.makedirs(os.path.join(ROOT, "tmp"), exist_ok=True)
        os.makedirs(os.path.join(ROOT, "logs"), exist_ok=True)
        self.fifo = os.path.join(ROOT, "tmp", "game-%d.ctl" % os.getpid())
        self.ctl = os.path.join(ROOT, "tmp", "ffmpeg-%d.ctl" % os.getpid())
        self.log = os.path.join(ROOT, "logs", "%s-%s.log" % (time.strftime("%Y%m%d-%H%M%S"), tag))
        self.proc = None
        self.argv = None
        self.sent = []

    def start(self, latched, sound=False):
        # guard (round 6): never shoot with a pk3 that overrides stock QL/pak01 content (a workshop reskin
        # made the ch12 blood magenta); the reason goes to the take log
        sys.path.insert(0, TOOLS)          # shoot.py runs with python3 -I (no script dir on sys.path)
        import ws_overrides
        bad = ws_overrides.offenders(BASEQ3)
        if bad and os.environ.get("SHOWCASE_ALLOW_OVERRIDES") == "diagnostics":
            log("WARNING: %d overriding pk3s allowed for a diagnostic A/B (SHOWCASE_ALLOW_OVERRIDES)" % len(bad))
        elif bad:
            msg = "REFUSED: %d pk3(s) in %s override stock content: %s" % (
                len(bad), BASEQ3, "; ".join("%s (%s)" % (k, ", ".join(v[:3])) for k, v in sorted(bad.items())[:8]))
            with open(self.log, "w") as f:
                f.write(msg + "\n")
            raise SystemExit(msg + " -- see " + self.log)
        for cfg in ("qzconfig.cfg", "repconfig.cfg", "autoexec.cfg"):
            with open(os.path.join(BASEQ3, cfg), "w") as f:
                f.write("// showcase: intentionally empty, every launch starts from defaults + shoot.py's cvars\n")
        pid = os.path.join(BASEQ3, "profile.pid")
        if os.path.exists(pid):
            os.remove(pid)  # our own home's stale lock file (a killed game); headless skips the dialog anyway
        if os.path.exists(self.fifo):
            os.remove(self.fifo)
        os.mkfifo(self.fifo)
        w, h = self.size
        args = ["./openql.x86_64", "+set", "fs_homepath", HOME, "+set", "com_headless", "1",
                "+set", "fs_skipWorkshop", "1",
                "+set", "cl_rendererDefault", "opengl1", "+set", "cl_renderer", "opengl2",
                "+set", "r_fullscreen", "0", "+set", "r_mode", "-1",
                "+set", "r_customWidth", str(w), "+set", "r_customHeight", str(h),
                "+set", "r_windowedMode", "-1", "+set", "r_windowedWidth", str(w), "+set", "r_windowedHeight", str(h),
                "+set", "s_initsound", "1" if sound else "0", "+set", "s_sdlSpeed", "48000",
                "+set", "s_volume", "0.7" if sound else "0", "+set", "s_musicvolume", "0", "+set", "com_maxfps", "125", "+set", "r_swapInterval", "0",
                "+set", "com_hunkMegs", "512", "+set", "cl_videoFrameRate", "60", "+set", "cl_aviPipeYUV", "1",
                "+set", "cg_draw2D", "0"]
        for k, v in latched.items():
            args += ["+set", k, str(v)]
        self.argv = args
        # sound is mixed for the capture only: SDL's dummy device, nothing reaches the desktop's speakers
        env = dict(os.environ, SHOWCASE_CTL=self.ctl, SDL_AUDIO_DRIVER="dummy")
        rw = os.open(self.fifo, os.O_RDWR)
        self.logf = open(self.log, "w")
        self.proc = subprocess.Popen(["stdbuf", "-oL", "-eL"] + args, cwd=GAME_DIR, stdin=rw, stdout=self.logf,
                                     stderr=subprocess.STDOUT, env=env)
        os.close(rw)
        end = time.time() + 180
        while "Common Initialization Complete" not in self.text():
            if not self.running():
                raise RuntimeError("the game exited while starting; see " + self.log)
            if time.time() > end:
                raise RuntimeError("the game did not start in 180 s; see " + self.log)
            time.sleep(0.3)
        time.sleep(1)
        self.send("echo ready")
        log("game up (pid %d), log %s" % (self.proc.pid, self.log))

    def running(self):
        return self.proc is not None and self.proc.poll() is None

    def text(self):
        try:
            with open(self.log, errors="replace") as f:
                return f.read()
        except FileNotFoundError:
            return ""

    def send(self, cmd, timeout=120):
        """Run console lines (one at a time: the game reads stdin in 256-byte chunks); return their output."""
        if not self.running():
            raise RuntimeError("the game is not running; see " + self.log)
        mark = "MARK_%d" % int(time.time() * 1e6)
        n = len(self.text())
        lines = [l.strip() for l in cmd.split("\n") if l.strip()]
        self.sent += lines
        fd = os.open(self.fifo, os.O_WRONLY)
        try:
            for line in lines + ["echo " + mark]:
                if len(line) > 240:
                    raise ValueError("console line over 240 chars: " + line[:60])
                os.write(fd, (line + "\n").encode())
                end = time.time() + 5
                while time.time() < end and self.running():
                    if struct.unpack("i", fcntl.ioctl(fd, termios.FIONREAD, b"\0\0\0\0"))[0] == 0:
                        break
                    time.sleep(0.002)
        finally:
            os.close(fd)
        end = time.time() + timeout
        while time.time() < end and self.running():
            t = self.text()
            i = t.find("\n" + mark, max(n - 1, 0))
            if i >= 0:
                return re.sub(r"\^[0-9a-zA-Z]", "", t[n:i]).strip()
            time.sleep(0.05)
        raise TimeoutError("the game did not answer: " + cmd[:80])

    def cvar(self, name):
        out = self.send(name)
        m = re.search(r'"%s" is:"([^"]*)"' % re.escape(name), out, re.I)
        latched = re.search(r'latched:\s*"([^"]*)"', out)
        return (m.group(1) if m else None), (latched.group(1) if latched else None)

    def cvars(self, names):
        """name -> (value, latched value or None), in one round trip."""
        out = self.send("\n".join(names))
        res = {}
        for line in out.splitlines():
            m = re.match(r'\s*"([^"]+)" is:"([^"]*)"(.*)', line)
            if m:
                lat = re.search(r'latched:\s*"([^"]*)"', m.group(3))
                res[m.group(1).lower()] = (m.group(2), lat.group(1) if lat else None)
        return {k: res.get(k.lower(), (None, None)) for k in names}

    def demo_pos(self):
        v, _ = self.cvar("cl_demoPos")
        return int(v) / 1000.0 if v not in (None, "") else None

    def load_demo(self, demo, live):
        n = self.text().count("CL_InitCGame:")
        self.send(set_lines(live))
        self.send("cl_freezeDemo 1; demo " + demo)
        end = time.time() + 240
        while self.text().count("CL_InitCGame:") <= n:
            tail = self.text()[-4000:]
            if "Couldn't load" in tail or "ERROR:" in tail:
                raise RuntimeError("demo load failed; see " + self.log)
            if time.time() > end or not self.running():
                raise RuntimeError("demo did not load; see " + self.log)
            time.sleep(0.2)
        time.sleep(1.5)
        self.send(set_lines(live))

    def seek(self, t):
        self.send("cl_freezeDemo 1; seekdemo %.3f" % t)
        end = time.time() + 240
        while time.time() < end:
            pos = self.demo_pos()
            if pos is not None and abs(pos - t) < 0.06:
                break
            time.sleep(0.05)
        else:
            raise RuntimeError("seek to %.3f did not land (at %s)" % (t, self.demo_pos()))
        self.send("wait 20")
        return self.demo_pos()

    def stop(self):
        if self.running():
            try:
                fd = os.open(self.fifo, os.O_WRONLY | os.O_NONBLOCK)
                os.write(fd, b"quit\n")
                os.close(fd)
                self.proc.wait(30)
            except Exception:
                self.proc.kill()  # only the game this script started
                self.proc.wait(10)
        self.proc = None
        for p in (self.fifo, self.ctl):
            if os.path.exists(p):
                os.remove(p)


def set_lines(cvars):
    return "\n".join('set %s "%s"' % (k, v) for k, v in cvars.items())


def ffprobe_frames(path):
    r = subprocess.run(["ffprobe", "-v", "error", "-count_packets", "-select_streams", "v:0", "-show_entries",
                        "stream=nb_read_packets,width,height,codec_name,pix_fmt", "-of", "json", path],
                       capture_output=True, text=True)
    s = json.loads(r.stdout)["streams"][0]
    return {"frames": int(s["nb_read_packets"]), "width": s["width"], "height": s["height"],
            "codec": s["codec_name"], "pix_fmt": s.get("pix_fmt")}


def shot_frames(spec):
    fps = spec.get("fps", 60)
    ts = float(spec.get("timescale", 1.0))
    if spec.get("frames"):
        return int(spec["frames"])
    length = float(spec["end"]) - float(spec["start"])
    for c in spec.get("camera", []) + spec.get("commands", []):
        m = re.match(r"\s*dc\s+freeze\s+([-\d.]+)\s+([\d.]+)", c)
        if m and float(spec["start"]) <= float(m.group(1)) <= float(spec["end"]):  # a freeze AT end counts too
            length += float(m.group(2))
    return int(round(length / ts * fps))


def take_paths(spec_path, spec, variant, suffix, scout):
    chapter = spec.get("chapter") or os.path.basename(os.path.dirname(os.path.abspath(spec_path)))
    shot = spec.get("id") or os.path.splitext(os.path.basename(spec_path))[0]
    base = os.path.join(ROOT, "scout", chapter, shot) if scout else os.path.join(TAKES, chapter, shot)
    os.makedirs(base, exist_ok=True)
    name = variant + ("-" + suffix if suffix else "")
    return chapter, shot, os.path.join(base, name + ".mkv"), os.path.join(base, name + ".json")


def capture(game, spec, variant, vcvars, out, codec_name, fps, sound=False):
    """One take: the demo is loaded, cvars set; seek, camera, record exactly N frames."""
    ts = float(spec.get("timescale", 1.0))
    preroll = float(spec.get("preroll", 1.0))
    start, end = float(spec["start"]), float(spec["end"])
    n = shot_frames(spec)
    trim = int(round(preroll / ts * fps))
    est = n * {"nvenc-lossless": 1.7e6, "nvenc-master": 0.5e6, "ffv1": 1.7e6, "x264-lossless": 2.0e6}.get(codec_name, 0.3e6)
    if free_gb() - est / 1e9 < MIN_FREE_GB:
        raise SystemExit("disk: %.1f GB free on %s, take needs ~%.1f GB, floor %.0f GB: not capturing"
                         % (free_gb(), TAKES, est / 1e9, MIN_FREE_GB))
    if spec.get("commands"):
        game.send("\n".join(spec["commands"]))
    game.send("dc clear")
    if spec.get("camera"):
        game.send("\n".join(spec["camera"]))
    pos0 = game.seek(start - preroll)
    if spec.get("after_seek"):
        game.send("\n".join(spec["after_seek"]))
    timed = ""
    last = 0
    for t_cmd, c in sorted(spec.get("timed", []), key=lambda x: float(x[0])):
        k = int(round((float(t_cmd) + preroll) / ts * fps))
        timed += "; wait %d; %s" % (max(1, k - last), c)
        last = k
    with open(game.ctl, "w") as f:
        f.write("OUT=%s\nCODEC=%s\nFRAMES=%d\nTRIM=%d\nARGS_LOG=%s\n" % (
            shlex.quote(out), shlex.quote(CODECS[codec_name]), n, trim, shlex.quote(out + ".ffmpeg-args")))
        if sound:
            # game sound, 48 kHz FLAC in the mkv; the pre-roll is cut from it too
            f.write("AUDIO=%s\nATRIM=%s\n" % (shlex.quote("-c:a flac -ar 48000"), "%.6f" % (trim / float(fps))))
    mark = len(game.text())
    t0 = time.time()
    game.send("cl_videoFrameRate %d; timescale %s; cl_freezeDemo 0; video showcase_%d%s" % (fps, ts, os.getpid(), timed))
    limit = t0 + 120 + (n + trim) * 1.0
    ok, msg = False, ""
    while time.time() < limit:
        t = game.text()[mark:]
        m = re.search(r"Wrote (\d+):(\d+) frames to", t)
        if m:
            ok, msg = True, m.group(0)
            break
        m = re.search(r"(ffmpeg could not finish.*|Could not start the video.*)", t)
        if m:
            msg = m.group(1)
            break
        if not game.running():
            msg = "game exited"
            break
        time.sleep(0.25)
    else:
        game.send("stopvideo")
        msg = "timeout, stopvideo sent"
    wall = time.time() - t0
    game.send("cl_freezeDemo 1; timescale 1")
    os.remove(game.ctl)
    if not ok:
        raise RuntimeError("take %s failed: %s (see %s)" % (variant, msg, game.log))
    probe = ffprobe_frames(out)
    return {"frames_expected": n, "preroll_frames_trimmed": trim, "probe": probe, "engine": msg,
            "seek_landed_at": pos0, "render_wall_s": round(wall, 2),
            "footage_s": round(probe["frames"] / fps, 3),
            "speed_footage_s_per_render_min": round(probe["frames"] / fps / wall * 60, 2),
            "bytes": os.path.getsize(out), "mb_per_footage_s": round(os.path.getsize(out) / 1e6 / (probe["frames"] / fps), 1),
            "frames_ok": probe["frames"] == n}


def cmd_render(a):
    spec = json.load(open(a.spec))
    if not spec.get("demo"):
        raise SystemExit("this spec has no demo: `video` only records during demo playback. Record a demo of the "
                         "place first (devmap + record), then point the spec at it.")
    demo = resolve_demo(spec["demo"])
    fps = int(spec.get("fps", 60))
    size = tuple(spec.get("size", (2560, 1440)))
    if a.size:
        size = tuple(int(x) for x in a.size.split("x"))
    quality = spec.get("quality") or ("lossless" if len(spec["variants"]) > 1 else "master")
    if quality not in QUALITY:
        raise SystemExit("quality must be lossless or master")
    codec = a.codec or ("x264-scout" if a.scout else QUALITY[quality])
    # game sound for 1x takes (slow motion stays silent: sound design covers it); "sound": false turns it off
    sound = float(spec.get("timescale", 1.0)) == 1.0 and spec.get("sound", True) and not a.scout
    look_latched, look_live = load_look(spec.get("look", DEFAULT_LOOK))
    base = {k: str(v) for k, v in spec.get("base_cvars", {}).items()}
    variants = spec["variants"]
    names = a.variants.split(",") if a.variants else list(variants)
    latched_mode = bool(spec.get("latched", False))
    commit = build_commit()

    def cvars_for(v):
        launch = dict(look_latched)
        launch.update(look_live)
        launch.update(base)
        launch.update({k: str(x) for k, x in variants[v].items()})
        return launch

    todo = []
    for v in names:
        chapter, shot, out, meta = take_paths(a.spec, spec, v, a.suffix, a.scout)
        if os.path.exists(out) and not a.force:
            raise SystemExit("%s exists: pick a --suffix (takes are never overwritten without --force)" % out)
        todo.append((v, chapter, shot, out, meta))

    if not latched_mode:
        # one launch: latched cvars must be the same in every variant
        # one launch for all variants; a latched cvar that differs is caught after the load
        groups = [(cvars_for(names[0]), todo)]
    else:
        groups = [(cvars_for(t[0]), [t]) for t in todo]

    results = []
    with GpuLock():
        for launch, items in groups:
            game = Game(items[0][2] + "-" + items[0][0], size)
            try:
                game.start(launch, sound=sound)
                for (v, chapter, shot, out, meta) in items:
                    live = cvars_for(v)
                    log("%s/%s %s: loading %s" % (chapter, shot, v, demo))
                    game.load_demo(demo, live)
                    actual, problems = game.cvars(list(live)), []
                    for k, (val, pending) in actual.items():
                        if pending is not None:
                            problems.append("%s latched to %s (needs a launch per variant: latched true)" % (k, pending))
                    actual = {k: val for k, (val, pending) in actual.items()}
                    if problems:
                        raise RuntimeError("; ".join(problems))
                    log("%s: capturing %d frames (%s)" % (v, shot_frames(spec), codec))
                    r = capture(game, spec, v, live, out, codec, fps, sound=sound)
                    rec = {"shot": shot, "chapter": chapter, "variant": v, "spec": os.path.abspath(a.spec),
                           "spec_content": spec, "demo": demo, "start": spec["start"], "end": spec["end"],
                           "timescale": float(spec.get("timescale", 1.0)), "fps": fps, "size": list(size),
                           "slowmo_method": "game timescale %s with a %d fps capture: each video frame advances "
                                            "1000/%d*timescale ms of demo time (cl_main.c); no retime" %
                                            (spec.get("timescale", 1.0), fps, fps),
                           "look": spec.get("look", DEFAULT_LOOK), "cvars": live, "cvars_actual": actual,
                           "launch_cvars": launch, "build": commit, "game_dir": GAME_DIR,
                           "command_line": game.argv, "console": game.sent, "codec": codec,
                           "codec_args": CODECS[codec], "quality": quality, "sound": bool(sound), "log": game.log,
                           "time": time.strftime("%Y-%m-%dT%H:%M:%S%z")}
                    rec.update(r)
                    if os.path.exists(out + ".ffmpeg-args"):
                        rec["ffmpeg_command"] = open(out + ".ffmpeg-args").read().strip()
                        os.remove(out + ".ffmpeg-args")
                    game.sent = []
                    json.dump(rec, open(meta, "w"), indent=1)
                    log("%s: %d/%d frames, %.1f s render, %.1f MB/s of footage -> %s" % (
                        v, r["probe"]["frames"], r["frames_expected"], r["render_wall_s"], r["mb_per_footage_s"], out))
                    results.append(rec)
            finally:
                game.stop()
    bad = [r["variant"] for r in results if not r["frames_ok"]]
    if bad:
        log("WARNING: frame count differs from the spec in: " + ", ".join(bad))
    return results


def cmd_console(a):
    demo = resolve_demo(a.demo)
    look_latched, look_live = load_look(a.look)
    launch = dict(look_latched)
    launch.update(look_live)
    game = Game("console", (1280, 720))
    with GpuLock():
        try:
            game.start(launch)
            game.load_demo(demo, look_live)
            game.seek(float(a.time))
            for c in a.commands:
                print("] " + c)
                print(game.send(c))
        finally:
            game.stop()


def cmd_still(a):
    """Stills of one variant at demo times (camera applied), for scouting."""
    spec = json.load(open(a.spec))
    demo = resolve_demo(spec["demo"])
    look_latched, look_live = load_look(spec.get("look", DEFAULT_LOOK))
    cv = dict(look_latched)
    cv.update(look_live)
    cv.update({k: str(v) for k, v in spec.get("base_cvars", {}).items()})
    cv.update({k: str(v) for k, v in spec["variants"][a.variant].items()})
    chapter, shot, out, _ = take_paths(a.spec, spec, a.variant, "", True)
    game = Game("still", (2560, 1440))
    shots = []
    with GpuLock():
        try:
            game.start(cv)
            game.load_demo(demo, cv)
            cams = [[x.strip() for x in c.split(";") if x.strip()] for c in a.cam] or [spec.get("camera", [])]
            for ci, cam in enumerate(cams):
                post = spec.get("after_seek", []) + [x for x in cam if x.startswith("broadcast")]
                cam = [x for x in cam if not x.startswith("broadcast")]
                game.send("dc clear")
                if cam:
                    game.send("\n".join(cam))
                for t in a.times:
                    game.seek(float(t))
                    if cam:
                        game.send("dc at %s" % t)   # olympics: a frozen demo does not advance the director clock
                    if post:
                        game.send("\n".join(post))
                    if a.extra:
                        game.send("\n".join(x.strip() for x in a.extra.split(";") if x.strip()))
                    name = "still_%d_%d_%s" % (os.getpid(), ci, str(t).replace(".", "_"))
                    game.send("wait 90; screenshotJPEG " + name)
                    src = os.path.join(BASEQ3, "screenshots", name + ".jpg")
                    end = time.time() + 20
                    while not os.path.exists(src) and time.time() < end:
                        time.sleep(0.1)
                    time.sleep(0.5)
                    tag = ("_cam%d" % ci) if a.cam else ""
                    dst = os.path.join(os.path.dirname(out), "%s%s_t%s.jpg" % (a.variant, tag, t))
                    shutil.move(src, dst)
                    if cam:
                        game.send("dc at off")
                    shots.append(dst)
                    print(dst)
        finally:
            game.stop()


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)
    r = sub.add_parser("render")
    r.add_argument("spec")
    r.add_argument("--variants")
    r.add_argument("--suffix", default="")
    r.add_argument("--codec", choices=sorted(CODECS))
    r.add_argument("--size")
    r.add_argument("--scout", action="store_true", help="write into scout/ (default codec x264-scout)")
    r.add_argument("--force", action="store_true")
    c = sub.add_parser("console")
    c.add_argument("demo")
    c.add_argument("time")
    c.add_argument("commands", nargs="*")
    c.add_argument("--look", default=DEFAULT_LOOK)
    s = sub.add_parser("still")
    s.add_argument("spec")
    s.add_argument("variant")
    s.add_argument("times", nargs="+")
    s.add_argument("--extra", default="", help="console commands after each seek (';'-separated), e.g. +scores")
    s.add_argument("--cam", action="append", default=[],
                   help="camera commands for one set of stills (repeatable; ';'-separated dc lines), instead of the spec's")
    a = p.parse_args()
    {"render": cmd_render, "console": cmd_console, "still": cmd_still}[a.cmd](a)


if __name__ == "__main__":
    main()
