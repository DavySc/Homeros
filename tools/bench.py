#!/usr/bin/env python3
"""Benchmark editors in a terminal, the same way for each: Homeros (-t),
Neovim with a config, Emacs -nw with a config.  Every editor runs in a
pty of ROWS x COLS; what it draws is read back through pyte, so "visible"
means the text reached the screen as a terminal would show it.  Keys are
Vim's (evil in Emacs).

usage: bench.py [-n RUNS] [-t TEST,...] [-o OUT.json] [-k NAME=KEYS] [-w NAME=COMMAND]
                NAME=COMMAND ...
  COMMAND is split like a shell would; the file (if any) is appended.
  -k: keys (Python escapes) NAME's editor gets once a file is on screen,
  one at a time, outside every timing: kittymax needs "\x18o\x07" (C-x o,
  then C-g to leave repeat-mode, where o repeats C-x o), as it opens its
  start screen beside a file named on its command line and selects it.
  -w: NAME's command for the window test.
  Each run goes through every test, and each test through every editor, so
  editors alternate (A B C A B C ...) as CLAUDE.md asks, and so does the floor.
  Latencies print p50 and p99 of all keys pooled, with the range of the
  per-run p50s and p99s; other numbers the median and range of the runs.
  Davy's three, as measured on 2026-12-06 (pyte from tools.nix):
    tools/bench.py -o out.json -k 'kittymax=\x18o\x07' homeros="./homeros -t" \
      my-nvim=nvim kittymax="kittymax -nw"
  and in a window, under sway with wtype:
    tools/bench.py -t window -k 'kittymax=\x18o\x07' -w homeros=./homeros \
      -w kittymax=kittymax homeros="./homeros -t" kittymax="kittymax -nw"

Tests (each run starts the editor afresh in a new temporary directory):
  floor    the pty's own key-to-screen time, once per run (as "pty"): type's
           keys sent to cat in raw mode; the editors' typing, scroll and gd
           times all contain it
  start    a 200-line text file, warm cache (written just before, binaries
           warm after run 1): time to its first line on screen; time to
           the last output before 1 s of quiet ("settled"); then RSS, PSS
           and threads; then 20 s idle: CPU time and context switches
  empty    no file: time to 20 words on screen, settled (5 s cap: an
           animated start screen never settles), RSS, idle as above
  type     300 letters typed on new lines of the text file (Enter after
           every 50, untimed), each sent once the previous one is on screen:
           key to screen, per key
  scroll   80 Ctrl-D through a 2,300-line C file: key to the next page's
           function names on screen
  big      a 100 MB text file, warm cache: time to its first line, settled, RSS; then G:
           key to the last line on screen (Emacs first asks "really open?":
           y is sent and the times count from it)
  sql      a T-SQL file changed and saved with :w (format on save): key to
           the formatted text on disk, polled every 2 ms or more
  clangd   a C project with compile_commands.json: the cursor put on a call
           (0.6 s), then gd, repeated every 0.5 s until the definition (in
           another file) is on screen, timed from the first gd: not a cold
           start, clangd has had those 0.6 s; then 20 warm gd (Ctrl-O back between them); RSS of the editor
           alone and with its children (clangd)
  window   (only with -t window, for editors given -w NAME=COMMAND, under a
           running Wayland compositor with wtype, e.g. headless sway) the
           editor's own WAYLAND_DEBUG log: start to the first commit with a
           buffer; 10 s idle (after the -k keys); 100 letters typed 50 ms
           apart: the key's arrival (wl_keyboard.key, as the client logs it
           on dispatch) to the next commit, which may wait for the
           compositor's frame callback.  This compares editors; DESIGN.md's
           window gates are measured by src/wl/test/bench.c, on the
           editor's own loop and without the logging's cost
"""
import fcntl, json, os, pty, random, re, select, shlex, shutil, signal, statistics
import struct, subprocess, sys, tempfile, termios, time
import pyte

ROWS, COLS = 50, 160
QUIET = 1.0          # seconds of no output that count as settled
IDLE = 20.0          # seconds of idle measured: DESIGN.md's target is 0 wake-ups in 20 s

# ---------------------------------------------------------------- processes

def tree(pid):
    """pid and its descendants"""
    kids = {}
    for p in os.listdir("/proc"):
        if p.isdigit():
            try: st = open("/proc/%s/stat" % p).read()
            except OSError: continue
            ppid = int(st[st.rindex(")") + 2:].split()[1])
            kids.setdefault(ppid, []).append(int(p))
    out, todo = [], [pid]
    while todo:
        p = todo.pop(); out.append(p); todo += kids.get(p, [])
    return out

def comm(pid):
    try: return open("/proc/%d/comm" % pid).read().strip()
    except OSError: return "?"

def counters(pids):
    """(cpu seconds, context switches, threads, rss kB, pss kB) summed"""
    tck = os.sysconf("SC_CLK_TCK"); cpu = sw = th = rss = pss = 0
    for p in pids:
        try:
            st = open("/proc/%d/stat" % p).read()
            f = st[st.rindex(")") + 2:].split()
            cpu += (int(f[11]) + int(f[12])) / tck
            for t in os.listdir("/proc/%d/task" % p):
                for l in open("/proc/%d/task/%s/status" % (p, t)):
                    if l.startswith(("voluntary_ctxt", "nonvoluntary_ctxt")): sw += int(l.split()[1])
                th += 1
            for l in open("/proc/%d/smaps_rollup" % p):
                if l.startswith("Rss:"): rss += int(l.split()[1])
                if l.startswith("Pss:"): pss += int(l.split()[1])
        except OSError: pass
    return cpu, sw, th, rss, pss

# ---------------------------------------------------------------- the pty

AFTER = {}   # NAME -> keys sent once a file is on screen (-k)
NOW = ""     # the NAME being measured

class Ed:
    def __init__(self, argv, cwd):
        self.after = AFTER.get(NOW, b"")
        self.t0 = time.monotonic()
        pid, fd = pty.fork()
        if pid == 0:
            fcntl.ioctl(0, termios.TIOCSWINSZ, struct.pack("HHHH", ROWS, COLS, 0, 0))
            os.chdir(cwd)
            os.environ.update(TERM="xterm-256color", COLORTERM="truecolor")
            try: os.execvp(argv[0], argv)
            finally: os._exit(127)
        self.pid, self.fd = pid, fd
        self.scr = pyte.Screen(COLS, ROWS); self.stream = pyte.ByteStream(self.scr)
        self.last = self.t0           # time of the last output
        self.dead = False
        self.tail = b""

    def pump(self, timeout):
        """reads what is there within timeout; returns the read's time or None"""
        if self.dead: time.sleep(timeout); return None
        r, _, _ = select.select([self.fd], [], [], timeout)
        if not r: return None
        try: b = os.read(self.fd, 1 << 20)
        except OSError: b = b""
        t = time.monotonic()
        if not b: self.dead = True; return None
        self.answer(b); self.stream.feed(b); self.last = t
        return t

    def answer(self, b):
        """answers the terminal queries in b, as a terminal would at once"""
        buf = self.tail + b
        for m in QUERY.finditer(buf):
            if m.end() > len(self.tail): os.write(self.fd, answer(self, m))
        self.tail = buf[-64:]

    def text(self): return "\n".join(self.scr.display)

    def until(self, pred, limit):
        """the time pred() first held, reading output; None after limit s.
        Parsing (pyte: 3 to 20 ms a screen) stays off the clock: chunks are
        read and timestamped raw, and parsed only once 20 ms pass without
        output; the time returned is that of the chunk after which pred held"""
        end = time.monotonic() + limit
        pending, asked = [], False
        while True:
            left = end - time.monotonic()
            if left <= 0 and not pending: return None
            r = []
            if left > 0 and not self.dead:
                r, _, _ = select.select([self.fd], [], [], 0.02 if pending else min(0.05, left))
            if r:
                try: b = os.read(self.fd, 1 << 20)
                except OSError: b = b""
                t = time.monotonic()
                if not b: self.dead = True; continue
                self.answer(b); pending.append((t, b)); continue
            if not pending and not asked:
                # already true?  Asked only in a quiet gap: a screen read
                # (2 ms) between the key and the first read would be timed
                asked = True
                if pred(): return time.monotonic()
                continue
            hit = None
            for t, b in pending:
                self.stream.feed(b); self.last = t
                if hit is None and pred(): hit = t
            pending = []
            if hit is not None: return hit
            if self.dead: return None

    def settle(self, limit=30.0):
        """time of the last output before QUIET s of none"""
        end = time.monotonic() + limit
        while time.monotonic() < end:
            if self.pump(0.05) is None and time.monotonic() - self.last >= QUIET: break
        return self.last

    def opened(self, marker, limit=30):
        """time marker reached the screen; then the editor's -k keys, if any"""
        t = self.until(lambda: marker in self.text(), limit)
        self.focus(); return t

    def focus(self):
        if self.after:      # 2 s: kittymax draws its start screen after the file
            self.until(lambda: False, 2)
            for k in self.after:     # one at a time: a C-g with C-x o in one read aborts it
                self.send(bytes([k])); self.until(lambda: False, 0.3)

    def send(self, b):
        t = time.monotonic(); os.write(self.fd, b); return t

    def kill(self):
        for p in reversed(tree(self.pid)):
            try: os.kill(p, signal.SIGKILL)
            except OSError: pass
        try: os.waitpid(self.pid, 0)
        except ChildProcessError: pass
        os.close(self.fd)

# A real terminal answers these queries; Emacs waits up to 2 s for DA2 and
# Neovim asks several.  The answers are kitty's (Davy's Linux terminal is a
# kitty-like one: hypothesis), with Catppuccin Mocha's background.
QUERY = re.compile(rb"\x1b\[(>?)0?c|\x1b\[5n|\x1b\[6n|\x1b\[\?(\d+)\$p|\x1b\](1[01]);\?(?:\x07|\x1b\\)|\x1bP\+q[0-9a-fA-F;]*\x1b\\|\x1b\[\?u")

def answer(ed, m):
    q = m.group(0)
    if q.startswith(b"\x1b[") and q.endswith(b"c"):
        return b"\x1b[>1;4000;39c" if m.group(1) else b"\x1b[?62;22;52c"
    if q == b"\x1b[5n": return b"\x1b[0n"
    if q == b"\x1b[6n": return b"\x1b[%d;%dR" % (ed.scr.cursor.y + 1, ed.scr.cursor.x + 1)
    if m.group(2): return b"\x1b[?%s;%d$y" % (m.group(2), 2 if m.group(2) in (b"2026", b"2004", b"1004") else 0)
    if m.group(3): return b"\x1b]%s;rgb:%s\x1b\\" % (m.group(3), b"1e1e/1e1e/2e2e" if m.group(3) == b"11" else b"cdcd/d6d6/f4f4")
    if q.startswith(b"\x1bP"): return b"\x1bP0+r\x1b\\"
    if q == b"\x1b[?u": return b"\x1b[?0u"
    return b""

def ms(a, b): return None if a is None or b is None else (a - b) * 1000

def measure_idle(ed):
    pids = tree(ed.pid)
    c0, s0, th, rss, pss = counters(pids)
    t0 = time.monotonic(); outputs = 0
    while time.monotonic() - t0 < IDLE:
        if ed.pump(0.2) is not None: outputs += 1
    c1, s1, _, _, _ = counters(pids)
    return dict(rss_mb=rss / 1024, pss_mb=pss / 1024, threads=th, procs=len(pids),
                idle_cpu_ms=(c1 - c0) * 1000, idle_switches=s1 - s0, idle_outputs=outputs)

# ---------------------------------------------------------------- files

LOREM = ("the quick brown fox jumps over the lazy dog while seven wizards hex "
         "a jolly sphinx of black quartz judging my vow ").split()

def text_file(path, lines, first="BENCHFIRST", last="BENCHLAST"):
    rnd = random.Random(1)
    with open(path, "w") as f:
        f.write(first + "\n")
        for _ in range(lines - 2): f.write(" ".join(rnd.choice(LOREM) for _ in range(12)) + "\n")
        f.write(last + "\n")

def big_file(path, mb):
    rnd = random.Random(2)
    line = lambda: " ".join(rnd.choice(LOREM) for _ in range(14)) + "\n"
    block = "".join(line() for _ in range(1000)).encode()
    with open(path, "wb") as f:
        f.write(b"BENCHFIRST\n")
        for _ in range(mb * 2**20 // len(block)): f.write(block)
        f.write(b"BENCHLAST\n")

def c_file(path, n=2300):
    """n lines of plausible C: functions of 23 lines, each with a numbered marker"""
    with open(path, "w") as f:
        f.write("#include <stdio.h>\n#include <string.h>\n\n")
        i = 0
        while i * 23 < n:
            f.write("/* fn%04d: sums the bytes of s until a zero, as a check */\n" % i)
            f.write("static int fn%04d(const char *s, int k)\n{\n\tint t = 0;\n" % i)
            for j in range(16):
                f.write("\tif (s[%d] == 0) return t + k * %d; t += s[%d] ^ %d;\n" % (j, j, j, i % 251))
            f.write("\treturn t;\n}\n\n")
            i += 1
        f.write("int main(void) { return fn0000(\"x\", 1) > 0; }\n")

SQL = """select a.id, b.name, count(*) as n from dbo.orders a inner join dbo.customers b on a.customer_id = b.id
where a.created > '2026-01-01' and b.active = 1 and (a.total > 100 or a.discount is not null) group by a.id, b.name having count(*) > 2 order by n desc;
update dbo.orders set status = 'done', closed = getdate() where id in (select id from dbo.orders where status = 'open' and created < '2025-01-01');
insert into dbo.audit (who, what, at) values ('bench', 'format', getdate());
"""

def sql_files(d):
    with open(os.path.join(d, "query.tsql.sql"), "w") as f:
        for _ in range(25): f.write(SQL)
    open(os.path.join(d, ".sqlfluff"), "w").write("[sqlfluff]\ndialect = tsql\n")
    return "query.tsql.sql"

def c_project(d):
    open(os.path.join(d, "util.h"), "w").write("int helper_sum(const char *s);\n")
    with open(os.path.join(d, "util.c"), "w") as f:
        f.write("/* UTILMARK */\n#include \"util.h\"\n\n")
        f.write("int helper_sum(const char *s)\n{\n\tint t = 0;\n\twhile (*s) t += *s++;\n\treturn t;\n}\n")
    with open(os.path.join(d, "main.c"), "w") as f:
        f.write("/* MAINMARK */\n#include <stdio.h>\n#include \"util.h\"\n\n")
        f.write("int main(int argc, char **argv)\n{\n\tint n = 0;\n")
        f.write("\tfor (int i = 1; i < argc; i++)\n\t\tn += helper_sum(argv[i]);\n")
        f.write("\tprintf(\"%d\\n\", n);\n\treturn 0;\n}\n")
    cc = [dict(directory=d, file=os.path.join(d, f), arguments=["cc", "-c", f])
          for f in ("main.c", "util.c")]
    json.dump(cc, open(os.path.join(d, "compile_commands.json"), "w"))

# ---------------------------------------------------------------- tests

def on_screen(ed, s): return lambda: s in ed.text()

def t_start(argv, d):
    text_file(os.path.join(d, "a.txt"), 200)
    ed = Ed(argv + ["a.txt"], d)
    try:
        first = ed.until(on_screen(ed, "BENCHFIRST"), 30)
        settled = ed.settle(5)      # an animated splash never settles: 5 s cap
        r = dict(first_ms=ms(first, ed.t0), settled_ms=ms(settled, ed.t0))
        r.update(measure_idle(ed)); return r
    finally: ed.kill()

def t_empty(argv, d):
    ed = Ed(argv, d)
    try:
        first = ed.until(lambda: len(ed.text().split()) > 20, 30)   # something drawn
        settled = ed.settle(5)      # an animated start screen never settles: 5 s cap
        r = dict(first_ms=ms(first, ed.t0), settled_ms=ms(settled, ed.t0))
        r.update(measure_idle(ed)); return r
    finally: ed.kill()

ESC_GAP = 0.3   # after Esc: an Esc and a key at once are Alt-key

FLOOR = ["sh", "-c", "stty raw -echo; exec cat"]

def t_type(argv, d, n=300):
    text_file(os.path.join(d, "a.txt"), 200)
    ed = Ed(argv + ["a.txt"], d)
    try:
        if argv == FLOOR: ed.settle(0.5)
        else: ed.opened("BENCHFIRST"); ed.settle(5); ed.send(b"o"); ed.settle(5)
        typed, lat, miss = "", [], 0
        rnd = random.Random(3)
        for i in range(n):
            if i and i % 50 == 0:       # a new line, untimed: no wrapping
                ed.send(b"\r"); ed.until(lambda: False, 0.2); typed = ""
            c = rnd.choice("abcdefghijklmnopqrstuvwxyz")
            typed += c
            tail = typed[-12:] if len(typed) >= 4 else None
            t = ed.send(c.encode())
            if tail is None: ed.until(lambda: False, 0.1); continue   # too short to find
            got = ed.until(on_screen(ed, tail), 2)
            if got is None: miss += 1
            else: lat.append(ms(got, t))
            time.sleep(0.02 + rnd.random() * 0.01)
        return dict(type_ms=lat, type_missed=miss)
    finally: ed.kill()

def t_scroll(argv, d, n=80):
    c_file(os.path.join(d, "s.c"))
    ed = Ed(argv + ["s.c"], d)
    try:
        ed.opened("fn0000"); ed.settle(5)
        lat, miss = [], 0
        for i in range(n):
            # the numbered function names on screen change with each page
            before = set(re.findall(r"fn\d{4}", ed.text()))
            t = ed.send(b"\x04")
            got = ed.until(lambda: set(re.findall(r"fn\d{4}", ed.text())) - before, 2)
            if got is None: miss += 1
            else: lat.append(ms(got, t))
            time.sleep(0.03)
        return dict(scroll_ms=lat, scroll_missed=miss)
    finally: ed.kill()

def t_big(argv, d):
    big_file(os.path.join(d, "big.txt"), 100)
    ed = Ed(argv + ["big.txt"], d)
    try:
        t0 = ed.t0
        first = ed.until(lambda: "BENCHFIRST" in ed.text() or "really open" in ed.text(), 120)
        asked = first is not None and "really open" in ed.text()
        if asked:       # Emacs's large-file question: timed from the answer
            ed.settle(1); t0 = ed.send(b"y"); first = ed.until(on_screen(ed, "BENCHFIRST"), 120)
        settled = ed.settle(10)     # an animated splash never settles: 10 s cap
        r = dict(first_ms=ms(first, t0), settled_ms=ms(settled, t0), asked=asked)
        c = counters(tree(ed.pid)); r.update(rss_mb=c[3] / 1024, pss_mb=c[4] / 1024)
        ed.focus()
        t = ed.send(b"G")
        r["G_ms"] = ms(ed.until(on_screen(ed, "BENCHLAST"), 60), t)
        return r
    finally: ed.kill()

def t_sql(argv, d):
    name = sql_files(d)
    path = os.path.join(d, name)
    orig = open(path, "rb").read()
    ed = Ed(argv + [name], d)
    try:
        ed.opened("select a.id"); ed.settle(5)
        # Emacs saves nothing (and formats nothing) in an unchanged buffer, so
        # change it first: a comment line at the end
        ed.send(b"Go-- end"); ed.until(lambda: False, 0.5); ed.send(b"\x1b"); ed.until(lambda: False, ESC_GAP)
        seen = []       # (time, content) of each distinct content on disk
        t = ed.send(b":w\r")
        end = t + 40; prev = orig
        while time.monotonic() < end:
            ed.pump(0.002)
            try: cur = open(path, "rb").read()
            except OSError: continue
            if cur != prev: seen.append((time.monotonic(), cur)); prev = cur
            if seen and time.monotonic() - seen[-1][0] > 12: break   # sqlfluff: 8 s
        final = prev
        done = next((tt for tt, c in seen if c == final), None)
        return dict(sql_ms=ms(done, t), sql_formatted=final.count(b"\n") > orig.count(b"\n") + 10,
                    sql_writes=len(seen), sql_bytes=len(final))
    finally: ed.kill()

def t_clangd(argv, d, warm=20):
    c_project(d)
    ed = Ed(argv + ["main.c"], d)
    try:
        ed.opened("MAINMARK")
        # line 9 is "\t\tn += helper_sum(argv[i]);": ^ww puts the cursor on the call
        # (a / search is not portable: kittymax binds / to its own search)
        ed.send(b":9\r"); ed.until(lambda: False, 0.3); ed.send(b"^ww"); ed.until(lambda: False, 0.3)
        in_util = lambda: "UTILMARK" in ed.text() and "MAINMARK" not in ed.text()
        in_main = lambda: "MAINMARK" in ed.text()
        # not a cold start: the server has had the 0.6 s of placing the
        # cursor (and kittymax 2.9 s more of -k keys); a gd sent before it
        # is ready is sent again every 0.5 s
        cold = None; end = time.monotonic() + 60; first = None
        while time.monotonic() < end and cold is None:
            t = ed.send(b"gd"); first = first or t; cold = ed.until(in_util, 0.5)
        r = dict(first_gd_ms=ms(cold, first))
        if cold is None: return r
        ed.settle(5)
        lat, miss = [], 0
        for _ in range(warm):
            ed.send(b"\x0f"); ed.until(in_main, 2); ed.settle(3)
            t = ed.send(b"gd"); got = ed.until(in_util, 3)
            if got is None: miss += 1
            else: lat.append(ms(got, t))
            ed.settle(3)
        pids = tree(ed.pid)
        own = [p for p in pids if not comm(p).startswith("clangd")]
        c_all, c_own = counters(pids), counters(own)
        r.update(gd_ms=lat, gd_missed=miss, rss_mb=c_own[3] / 1024, rss_tree_mb=c_all[3] / 1024,
                 procs=sorted(comm(p) for p in pids))
        return r
    finally: ed.kill()

def t_floor(argv, d):
    """the pty's own round trip: cat echoing in raw mode, once per run"""
    r = t_type(FLOOR, d); return dict(floor_ms=r["type_ms"])

# ---------------------------------------------------------------- window mode

# The window test reads the editor's own Wayland log (WAYLAND_DEBUG=1), in
# libwayland's two formats: "[ 895862.686]  -> wl_surface@16.commit()"
# (realtime microseconds mod 2^32, in ms) and, from 1.23, "[12:27:20.129904]
# {Default Queue}  -> wl_surface#9.commit()" (time of day).
WL_LINE = re.compile(r"^\[\s*(?:(\d+\.\d+)|(\d+):(\d+):(\d+\.\d+))\]\s+(?:\{[^}]*\}\s*)?(->)?\s*(.*)$")
WIN = {}     # NAME -> window command (-w)

def wl_now():
    t = time.time(); lt = time.localtime(t)
    return (int(t * 1e6) % 2**32) / 1000.0, ((lt.tm_hour * 60 + lt.tm_min) * 60 + lt.tm_sec + t % 1) * 1000

def wl_log(path, off=0):
    """(ms, sent, message, new format?) from offset off of the log"""
    with open(path, errors="replace") as f: f.seek(off); data = f.read()
    for l in data.splitlines():
        m = WL_LINE.match(l)
        if m: yield (float(m.group(1)) if m.group(1) else
                     ((int(m.group(2)) * 60 + int(m.group(3))) * 60 + float(m.group(4))) * 1000,
                     bool(m.group(5)), m.group(6).replace("#", "@"), m.group(1) is None)

def wtype(keys):
    """keys as -k gives them, through wtype; a control byte is Ctrl with its letter"""
    for k in keys:
        c = chr(k)
        args = ["-M", "ctrl", chr(k + 96), "-m", "ctrl"] if k < 32 else [c]
        subprocess.run(["wtype"] + args); time.sleep(0.3)

def t_window(argv, d, n=100):
    sock = os.path.join(os.environ.get("XDG_RUNTIME_DIR", ""), os.environ.get("WAYLAND_DISPLAY", "-"))
    if not os.path.exists(sock): raise RuntimeError("no Wayland compositor at " + sock)
    text_file(os.path.join(d, "a.txt"), 200)
    log = os.path.join(d, "wl.log")
    old, new = wl_now()
    p = subprocess.Popen(argv + ["a.txt"], cwd=d, env=dict(os.environ, WAYLAND_DEBUG="1"),
                         stdout=subprocess.DEVNULL, stderr=open(log, "w"), start_new_session=True)
    try:
        time.sleep(4); wtype(AFTER.get(NOW, b""))
        pids = tree(p.pid); c0 = counters(pids); time.sleep(IDLE); c1 = counters(pids)
        mark = os.path.getsize(log)
        rnd = random.Random(3)      # one wtype, so one keymap upload; 50 ms apart
        wtype(b"o"); subprocess.run(["wtype", "-d", "50", "".join(rnd.choice("abcdefghijklmnopqrstuvwxyz") for _ in range(n))])
        time.sleep(0.5)
        ev = list(wl_log(log))
        first = next((t for i, (t, out, m, _) in enumerate(ev) if out and m.endswith(".commit()")
                      and any(o and ".attach(wl_buffer" in x for _, o, x, _ in ev[max(0, i - 12):i])), None)
        t0 = new if ev and ev[0][3] else old
        lat, pending = [], []
        for t, out, m, _ in wl_log(log, mark):
            if not out and "wl_keyboard" in m and ".key(" in m and m.endswith(", 1)"): pending.append(t)
            elif out and m.endswith(".commit()"): lat += [t - k for k in pending]; pending = []
        return dict(first_ms=None if first is None else (first - t0) % (2**32 / 1000.0),
                    key_to_commit_ms=lat, rss_mb=c1[3] / 1024, threads=c1[2],
                    idle_cpu_ms=(c1[0] - c0[0]) * 1000, idle_switches=c1[1] - c0[1])
    finally:
        os.killpg(p.pid, signal.SIGKILL); p.wait()

TESTS = dict(floor=t_floor, start=t_start, empty=t_empty, type=t_type, scroll=t_scroll, big=t_big,
             sql=t_sql, clangd=t_clangd, window=t_window)

# ---------------------------------------------------------------- report

def stat(vals):
    vals = sorted(v for v in vals if v is not None)
    if not vals: return "-"
    return "%.1f (%.1f-%.1f)" % (statistics.median(vals), vals[0], vals[-1])

def lat_stat(lists):
    """per-key lists from several runs: median and p99 of all, and the ranges of per-run p50 and p99"""
    allv = sorted(v for l in lists for v in l)
    if not allv: return "-"
    p = lambda v, q: sorted(v)[min(len(v) - 1, int(q * len(v)))]
    p50s = [statistics.median(l) for l in lists if l]; p99s = [p(l, 0.99) for l in lists if l]
    return "p50 %.2f (run %.2f-%.2f) p99 %.2f (run %.2f-%.2f) n=%d" % (
        statistics.median(allv), min(p50s), max(p50s), p(allv, 0.99), min(p99s), max(p99s), len(allv))

def report(results):
    for test, per in results.items():
        print("\n== %s" % test)
        keys = []
        for runs in per.values():
            for r in runs:
                for k in r:
                    if k not in keys: keys.append(k)
        for k in keys:
            line = "  %-14s" % k
            for name, runs in per.items():
                vals = [r.get(k) for r in runs]
                if any(isinstance(v, list) and v and isinstance(v[0], (int, float)) for v in vals):
                    s = lat_stat([v for v in vals if isinstance(v, list)])
                elif all(isinstance(v, (int, float)) and not isinstance(v, bool) for v in vals if v is not None):
                    s = stat(vals)
                else:
                    s = ",".join(sorted(set(str(v) for v in vals)))[:60]
                line += " | %s: %s" % (name, s)
            print(line)

def main():
    a = sys.argv[1:]; runs = 5; tests = list(TESTS); out = None
    while a and a[0].startswith("-"):
        o = a.pop(0)
        if o == "-n": runs = int(a.pop(0))
        elif o == "-t": tests = a.pop(0).split(",")
        elif o == "-o": out = a.pop(0)
        elif o == "-w":
            n, c = a.pop(0).split("=", 1); WIN[n] = shlex.split(c)
        elif o == "-k":
            n, k = a.pop(0).split("=", 1); AFTER[n] = k.encode().decode("unicode_escape").encode("latin-1")
    eds = [(x.split("=", 1)[0], shlex.split(x.split("=", 1)[1])) for x in a]
    global NOW
    for n, argv in eds:
        if not shutil.which(argv[0]): sys.exit("bench.py: %s: no %s" % (n, argv[0]))
    results = {t: {n: [] for n, _ in ([("pty", FLOOR)] if t == "floor" else eds)} for t in tests}
    for i in range(runs):       # each run goes through every test, so the floor alternates with them
        for t in tests:
            for name, argv in ([("pty", FLOOR)] if t == "floor" else eds):
                if t == "window":
                    if name not in WIN: continue
                    argv = WIN[name]
                NOW = name
                d = tempfile.mkdtemp(prefix="bench-", dir="/var/tmp")
                try: r = TESTS[t](argv, d)
                except Exception as e: r = dict(error=repr(e))
                finally: shutil.rmtree(d, ignore_errors=True)
                results[t][name].append(r)
                print("%s %s run %d: %s" % (t, name, i + 1,
                      {k: (v if not isinstance(v, list) or not v or not isinstance(v[0], float)
                           else "%d values" % len(v)) for k, v in r.items()}), flush=True)
        if out: json.dump(results, open(out, "w"))
    report(results)

if __name__ == "__main__":
    main()
