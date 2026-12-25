#!/usr/bin/env python3
"""The engine's stepping against RAD's recorded traces, and Visual Studio's: oracle_trace.py <trace.exe> <traces dir> <programs dir> [wine]

Each trace is replayed by check/trace.c on the same program and compared line by line. Of a stop's reason only the
kind is compared: the thread's name and an exception's details are the frontend's words. check/trace_known.txt
lists the reviewed differences: such a trace is compared up to the line named there. Where RAD and Visual Studio part,
Visual Studio is followed (knowledge base 03, "A second reference"): each of its recordings beside the traces
(<traces dir>-vs, steps into and over, by address) must be ours to the end of the shorter, or part from it at the
step the list names.
"""
import os, re, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent))   # -I leaves it out
import compare_cdb

driver, traces, programs, wine = sys.argv[1], Path(sys.argv[2]), sys.argv[3], sys.argv[4:]
if not wine: driver = str((Path(programs) / driver).resolve())   # Windows looks for a program from where the caller stands
def kind(line): return re.sub(r'\[main_thread\s+(completed step|stopped at entry point|hit an exception).*\]$', r'[\1]', line)
known = {}   # trace: (the line up to which it is compared here, the line where it must differ or 0)
for l in (Path(__file__).parent / 'trace_known.txt').read_text().splitlines():
    if l.strip() and l[0] != '#' and l.split()[1] in ('all', 'wine' if wine else 'windows'): known[l.split()[0]] = (int(l.split()[2]), int(l.split()[3]))
    if l.strip() and l.split()[1] == 'vs': known['vs ' + l.split()[0]] = int(l.split()[2])
steps = bad = 0
files = [t for t in sorted(traces.glob('*.txt')) if not t.name.endswith('.eval.txt')]   # those are RAD's values, not steps (check/zoo_check.c)
def replay(t):
    name, script = t.name.split('.')[:2]
    with tempfile.TemporaryFile('w+') as out:   # no pipe: the first Wine programs start its services, which keep one open while other traces run
        try: subprocess.run(wine + [driver, name + '.exe', script, '600'], cwd=programs, stdout=out, stderr=subprocess.DEVNULL, timeout=120)
        except subprocess.TimeoutExpired: return None
        out.seek(0)
        return out.read()
pool = ThreadPoolExecutor(os.cpu_count() if wine else 1)   # Windows' runner is not known to step alike with its processors busy
for t, text in zip(files, pool.map(replay, files)):
    if bad: break   # a trace that differs settles it
    if text is None: bad += 1; print(f'{t.name}: no end in 120 s'); continue
    script = t.name.split('.')[1]
    want = [kind(l) for l in t.read_text().splitlines()]
    # RAD stops on the "never step into" rows of MSVC's "just my code" and goes into their call; cdb and we do neither
    # (knowledge base 03, "A second reference"). Where every step is of one kind, the trace less those stops is ours.
    if script in ('into', 'over'): want = [l for l in want if ':15732480 ' not in l and '__CheckForDebuggerJustMyCode' not in l]
    got = text.splitlines()
    other = traces.parent / (traces.name + '-vs') / t.name
    if other.exists():
        a, b = compare_cdb.rad(text), compare_cdb.vs(other)
        part = next((i for i in range(min(len(a), len(b))) if b[i][0] is not None and (not a[i][1].startswith('outside') if b[i][0] == 'outside' else a[i][0] != b[i][0])), None)
        if part != known.get('vs ' + t.name): bad += 1; print(f'{t.name}: parts from Visual Studio at step {part}, not {known.get("vs " + t.name)}')
    if t.name in known:   # past that line the two are in different places
        at, differs = known[t.name]
        if differs and got[differs - 1:differs] == want[differs - 1:differs]: bad += 1; print(f'{t.name}: the known difference at line {differs} is gone')
        want, got = want[:at - 1], got[:at - 1]
    steps += len(want)
    differ = [i for i in range(max(len(want), len(got))) if i >= len(want) or i >= len(got) or want[i] != got[i]]
    if differ:
        i = differ[0]; bad += 1
        print(f'{t.name}: {len(differ)} of {len(want)} lines differ, first at line {i + 1}:\n  RAD:  {want[i] if i < len(want) else "(no line)"}\n  ours: {got[i] if i < len(got) else "(no line)"}')
pool.shutdown(cancel_futures=True)
print(f'traces: {steps} steps in {len(files)} traces, {bad} traces differ')
sys.exit(1 if bad or not steps else 0)
