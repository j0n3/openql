#!/usr/bin/python3 -I
"""olyctl.py - a long-lived headless OpenQL (Olympics build) driven across separate shell calls.

  olyctl.py serve <tag> [+set k v ...]    start the game (foreground; run it in the background); stdin = fifo
  olyctl.py send <tag> "cmd" ["cmd" ...]   run console lines, print their output (waits for an echo mark)
  olyctl.py log <tag> [regex]              print the log (or the lines that match)
  olyctl.py stop <tag>                     quit the game (only the one this tag started)

Files: tmp/live-<tag>.fifo, logs/live-<tag>.log, tmp/live-<tag>.pid. Headless (com_headless 1), its own
fs_homepath (olympics/home), never touches the user's game, server or configs. The log lines get a wall
clock prefix "[t=12.345]" (seconds since serve) so console events can be matched to demo time.
"""
import fcntl, os, re, struct, subprocess, sys, termios, threading, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import shoot  # noqa: E402  (paths: GAME_DIR, HOME, BASEQ3, ROOT)

ROOT = shoot.ROOT


def paths(tag):
    return (os.path.join(ROOT, "tmp", "live-%s.fifo" % tag), os.path.join(ROOT, "logs", "live-%s.log" % tag),
            os.path.join(ROOT, "tmp", "live-%s.pid" % tag))


def serve(tag, extra):
    fifo, logp, pidp = paths(tag)
    for cfg in ("qzconfig.cfg", "repconfig.cfg", "autoexec.cfg"):
        with open(os.path.join(shoot.BASEQ3, cfg), "w") as f:
            f.write("// showcase olympics: intentionally empty\n")
    pid = os.path.join(shoot.BASEQ3, "profile.pid")
    if os.path.exists(pid):
        os.remove(pid)
    if os.path.exists(fifo):
        os.remove(fifo)
    os.mkfifo(fifo)
    args = ["./openql.x86_64", "+set", "fs_homepath", shoot.HOME, "+set", "com_headless", "1",
            "+set", "fs_skipWorkshop", "1", "+set", "cl_renderer", "opengl2",
            "+set", "r_fullscreen", "0", "+set", "r_mode", "-1", "+set", "r_customWidth", "960",
            "+set", "r_customHeight", "540", "+set", "s_initsound", "0", "+set", "com_maxfps", "125",
            "+set", "r_swapInterval", "0", "+set", "com_hunkMegs", "512", "+set", "name", "OpenQL",
            "+set", "net_port", "27991", "+set", "cl_aviPipeYUV", "1"] + extra
    rw = os.open(fifo, os.O_RDWR)
    t0 = time.time()
    logf = open(logp, "w", buffering=1)
    logf.write("[t=0.000] argv: %s\n" % " ".join(args))
    p = subprocess.Popen(["stdbuf", "-oL", "-eL"] + args, cwd=shoot.GAME_DIR, stdin=rw, stdout=subprocess.PIPE,
                         stderr=subprocess.STDOUT, env=dict(os.environ, SDL_AUDIO_DRIVER="dummy"))
    os.close(rw)
    open(pidp, "w").write(str(p.pid))
    glog = os.path.join(shoot.BASEQ3, "games.log")
    if os.path.exists(glog):
        os.rename(glog, glog + ".%d" % int(t0))  # one games.log per session (renamed, not deleted)

    def tail_glog():
        pos = 0
        while p.poll() is None:
            try:
                with open(glog, errors="replace") as g:
                    g.seek(pos)
                    chunk = g.read()
                    pos = g.tell()
                for l in chunk.splitlines():
                    logf.write("[t=%.3f] GLOG %s\n" % (time.time() - t0, l))
            except FileNotFoundError:
                pass
            time.sleep(0.05)
    threading.Thread(target=tail_glog, daemon=True).start()
    for raw in p.stdout:
        line = raw.decode("utf-8", "replace").rstrip("\n")
        logf.write("[t=%.3f] %s\n" % (time.time() - t0, line))
    p.wait()
    logf.write("[t=%.3f] exited %s\n" % (time.time() - t0, p.returncode))
    os.remove(pidp)


def text(tag):
    try:
        return open(paths(tag)[1], errors="replace").read()
    except FileNotFoundError:
        return ""


def send(tag, cmds, timeout=60):
    fifo, logp, pidp = paths(tag)
    if not os.path.exists(pidp):
        raise SystemExit("not running: " + tag)
    mark = "MARK_%d" % int(time.time() * 1e6)
    n = len(text(tag))
    fd = os.open(fifo, os.O_WRONLY)
    try:
        for line in [c for c in cmds if c.strip()] + ["echo " + mark]:
            os.write(fd, (line.strip() + "\n").encode())
            end = time.time() + 5
            while time.time() < end:
                if struct.unpack("i", fcntl.ioctl(fd, termios.FIONREAD, b"\0\0\0\0"))[0] == 0:
                    break
                time.sleep(0.002)
    finally:
        os.close(fd)
    end = time.time() + timeout
    while time.time() < end:
        t = text(tag)
        m = re.compile(r"\] " + mark).search(t, n)  # "[t=..] MARK", not the echoed "echo MARK"
        if m:
            j = t.rfind("\n", 0, m.start())
            return re.sub(r"\^[0-9a-zA-Z]", "", t[n:j]).strip()
        time.sleep(0.05)
    return re.sub(r"\^[0-9a-zA-Z]", "", text(tag)[n:]).strip() + "\n(timeout)"


def stop(tag):
    fifo, logp, pidp = paths(tag)
    if not os.path.exists(pidp):
        return
    pid = int(open(pidp).read())
    try:
        fd = os.open(fifo, os.O_WRONLY | os.O_NONBLOCK)
        os.write(fd, b"quit\n")
        os.close(fd)
    except OSError:
        pass
    for _ in range(100):
        if not os.path.exists(pidp):
            return
        time.sleep(0.2)
    os.kill(pid, 15)  # only the pid this tag started


def main():
    a = sys.argv[1:]
    if a[0] == "serve":
        serve(a[1], a[2:])
    elif a[0] == "send":
        print(send(a[1], a[2:]))
    elif a[0] == "log":
        t = text(a[1])
        if len(a) > 2:
            t = "\n".join(l for l in t.splitlines() if re.search(a[2], l))
        print(t[-20000:])
    elif a[0] == "stop":
        stop(a[1])


if __name__ == "__main__":
    main()
