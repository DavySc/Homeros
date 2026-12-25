#!/usr/bin/env python3
# Review of PR 320: broken variants of the passing mechanisms that the pull
# request does not list.  Each is a text replacement in the model; TLC then
# runs the passing configuration's properties.  Usage: mk.py <specs dir>
import subprocess, sys, os, re, shutil
src = sys.argv[1]
J = open(f"{src}/Journal.tla").read()
S = open(f"{src}/JournalSync.tla").read()
def sub(t, a, b):
    assert t.count(a) == 1, a
    return t.replace(a, b)
muts = [
 # name, module, text, cfg body, expected
 ("keepbase", "Journal", sub(J, "\\/ Lost /\\ based' = FALSE /\\ torn' \\in BOOLEAN /\\ UNCHANGED <<mem, written>>",
        "\\/ Lost /\\ torn' \\in BOOLEAN /\\ UNCHANGED <<mem, written, based>>"),
  'CONSTANTS Max = 4 Variant = "append"\nINVARIANTS Kill Power Warned', "fail"),
 ("synccut", "Journal", sub(J, "synced' = IF cut THEN synced ELSE written", "synced' = written"),
  'CONSTANTS Max = 4 Variant = "append"\nINVARIANTS Kill Power Warned', "fail"),
 ("retry", "Journal", sub(J, '/\\ (bad => Variant = "behind" /\\ based)', "/\\ TRUE"),
  'CONSTANTS Max = 4 Variant = "append"\nINVARIANTS Kill Power Warned', "fail"),
 ("quietlost", "Journal", sub(J, "Lost == pc' = \"idle\" /\\ text' = text + 1 /\\ Say(text + 1)",
        "Lost == pc' = \"idle\" /\\ text' = text + 1 /\\ UNCHANGED told"),
  'CONSTANTS Max = 4 Variant = "append"\nINVARIANTS Kill Power Warned', "fail"),
 ("quietsync", "Journal", sub(J, "based' = FALSE /\\ told' = text", "based' = FALSE /\\ UNCHANGED told"),
  'CONSTANTS Max = 4 Variant = "append"\nINVARIANTS Kill Power Warned', "fail"),
 ("fillbased", "Journal", sub(J, "\\/ Lost /\\ torn' \\in BOOLEAN /\\ UNCHANGED <<mem, based, written, cut>>",
        "\\/ Lost /\\ torn' \\in BOOLEAN /\\ based' = TRUE /\\ UNCHANGED <<mem, written, cut>>"),
  'CONSTANTS Max = 4 Variant = "append"\nINVARIANTS Kill Power Warned', "fail"),
 ("swapquietsync", "Journal", sub(J, "based' = FALSE /\\ told' = text", "based' = FALSE /\\ UNCHANGED told"),
  'CONSTANTS Max = 4 Variant = "swap"\nINVARIANTS Kill KillStrict Power Warned', "fail"),
 ("poll", "JournalSync", sub(S, "sleep' = IF left = {} THEN None", "sleep' = IF left = {} THEN Limit"),
  'CONSTANTS Bufs = {1, 2, 3} Limit = 4 Variant = "ok"\nCONSTRAINT Bound\nINVARIANTS Second Quiet', "fail"),
 ("longest", "JournalSync", sub(S, "/\\ \\A b \\in left : d <= Limit - wait[b]", "/\\ \\A b \\in left : d >= Limit - wait[b]"),
  'CONSTANTS Bufs = {1, 2, 3} Limit = 4 Variant = "ok"\nCONSTRAINT Bound\nINVARIANTS Second Quiet', "fail"),
 ("fromnow", "JournalSync", sub(sub(S, "ELSE CHOOSE d \\in 1..Limit : /\\ \\E b \\in left : d = Limit - wait[b]", "ELSE Limit"), "                                                       /\\ \\A b \\in left : d <= Limit - wait[b]\n", ""),
  'CONSTANTS Bufs = {1, 2, 3} Limit = 4 Variant = "ok"\nCONSTRAINT Bound\nINVARIANTS Second Quiet', "fail"),
]

PROP = "\nSyncTold == pc = \"idle\" /\\ bad => told = text\n====="
def withprop(t): return sub(t, "\n=====", PROP)
muts += [
 ("prop-append", "Journal", withprop(J), 'CONSTANTS Max = 4 Variant = "append"\nINVARIANTS Kill Power Warned SyncTold', "pass"),
 ("prop-swap", "Journal", withprop(J), 'CONSTANTS Max = 4 Variant = "swap"\nINVARIANTS Kill KillStrict Power Warned SyncTold', "pass"),
 ("prop-quietsync", "Journal", withprop(sub(J, "based' = FALSE /\\ told' = text", "based' = FALSE /\\ UNCHANGED told")),
  'CONSTANTS Max = 4 Variant = "append"\nINVARIANTS SyncTold', "fail"),
 ("wolf", "Journal", sub(J, "/\\ mem' = (IF torn THEN mem ELSE text + 1) /\\ UNCHANGED <<based, torn, told>>",
        "/\\ mem' = (IF torn THEN mem ELSE text + 1) /\\ told' = text + 1 /\\ UNCHANGED <<based, torn>>"),
  'CONSTANTS Max = 4 Variant = "append"\nINVARIANTS Kill Power Warned', "fail"),
 ("append-max8", "Journal", J, 'CONSTANTS Max = 8 Variant = "append"\nINVARIANTS Kill Power Warned', "pass"),
 ("swap-max8", "Journal", J, 'CONSTANTS Max = 8 Variant = "swap"\nINVARIANTS Kill KillStrict Power Warned', "pass"),
 ("sync-4x6", "JournalSync", S, 'CONSTANTS Bufs = {1, 2, 3, 4} Limit = 6 Variant = "ok"\nCONSTRAINT Bound\nINVARIANTS Second Quiet', "pass"),
 ("sync-2x10", "JournalSync", S, 'CONSTANTS Bufs = {1, 2} Limit = 10 Variant = "ok"\nCONSTRAINT Bound\nINVARIANTS Second Quiet', "pass"),
]
only = sys.argv[2:]
for name, mod, text, cfg, want in muts:
    if only and name not in only: continue
    d = f"out/{name}"; shutil.rmtree(d, ignore_errors=True); os.makedirs(d)
    open(f"{d}/{mod}.tla", "w").write(text)
    open(f"{d}/m.cfg", "w").write(cfg + "\nSPECIFICATION Spec\n")
    o = subprocess.run(["tlc", "-workers", "4", "-deadlock", "-metadir", f"{d}/states", "-config", "m.cfg", f"{mod}.tla"],
                       cwd=d, capture_output=True, text=True).stdout
    open(f"{d}/log", "w").write(o)
    if "No error has been found" in o: got = "pass"
    elif re.search("is violated|was violated", o): got = "fail (" + re.search(r"Invariant (\w+) is violated", o).group(1) + ")"
    else: got = "error"
    n = re.findall(r"(\d+) distinct states found", o)
    print(f"{name:14} {mod:12} want {want:5} got {got:15} {n[-1] if n else '?'} states")
