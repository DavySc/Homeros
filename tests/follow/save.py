"""save.py MODEL LOG: what the C did, as steps of the model, one history from each load to the next.
LOG is what test_file_save writes with TRACE=LOG.  SaveFollow.tla and InPlaceFollow.tla say that
every history is a path of the model (make follow).  The events: tests/test_file_save.c."""
import sys

EXT = {"E": "ExtWrite", "M": "ExtMove", "uf": "ExtDelete"}   # other programs
END = {"!": "Crash", ")ok": "Saved", ")changed": "Refuse", ")kept": "Kept", ")err": "Failed", ")unsynced": "Unsynced"}

def in_place(calls, end):
    out, at = [], 0
    for x in calls:
        if x in ("wb", "wf") and at == 1: out[first:first] = ["Start"]; at = 2   # so it did save, in place
        if x in EXT: out.append(EXT[x])
        elif x == "tf" and at == 0: at, first = 1, len(out)   # it opens the file right after this
        elif x == "sb": out.append("Copy"); at = 3
        elif x == "ff" and at == 3: out.append("Check"); at = 4
        elif x == "wf" and at < 5: out.append("Write"); at = 5
        elif x == "sf": at = 6
        elif x == "ff" and at == 6: out.append("Sync"); at = 7   # the identity it keeps is taken here
        elif x == "ub" and at > 4: out.append("Clean")
    return out

def swapped(calls, end):
    out, at = ["Start"], 0
    for i, x in enumerate(calls):
        if x in EXT: out.append(EXT[x])
        elif x == "tf" and at == 0: out.append("Check"); at = 1
        elif x == "st": out.append("WriteTmp")
        elif x in ("xf", "rf") and "rf" not in calls[i + 1:] and end != ")err": out.append("Swap")   # not one that was refused
        elif x == "sd" and end != ")unsynced": out.append("SyncDir")
    return out

model, log = sys.argv[1], open(sys.argv[2]).read().split()
hist, save, mode = [], None, {"Save": swapped, "SaveInPlace": in_place}[model]
for x in log:
    if x == "L0": hist.append(["ExtDelete", "Reload"])
    elif x == "L" or x == "ff" and save is None: hist.append([])   # any load takes the identity with this fstat
    elif x == "(": save = []
    elif x in END:
        how = in_place if "ff" in save else swapped
        if how == mode: hist[-1] += mode(save, x) + [END[x]]
        elif x == ")changed" and mode == in_place: hist[-1] += [EXT[y] for y in save if y in EXT] + ["Refuse"]
        else: hist[-1].append(None)   # the other model's
        save = None
    elif save is not None: save.append(x)
    elif x in EXT and hist: hist[-1].append(EXT[x])
hist = sorted({tuple(h) for h in hist if "Start" in h and None not in h})
print("---- MODULE %sT ----\nT == {%s}\n====" % (model, ",\n ".join("<<%s>>" % ", ".join('"%s"' % e for e in h) for h in hist)))
