#!/usr/bin/env python3
"""hostile.py OUTDIR: builds h.c to annotated assembly (gcc -gdwarf-4 -dA), rewrites one attribute of the debug info per
case (DIE offset, attribute, new directive) and links each as OUTDIR/<case>. The program itself is unchanged, so a
debugger still stops at h.c:11; only what the debug info claims is wrong."""
import os, re, subprocess, sys
here = os.path.dirname(os.path.abspath(__file__))
out = sys.argv[1]
os.makedirs(out, exist_ok=True)
subprocess.check_call(["gcc", "-O0", "-gdwarf-4", "-dA", "-S", "-o", out + "/h.s", here + "/h.c"])
lines = open(out + "/h.s").read().split("\n")

def find(die, attr):
    i = next(k for k, l in enumerate(lines) if re.search(r"\(DIE \(0x%x\) " % die, l))
    if attr is None: return i
    for k in range(i + 1, len(lines)):
        if "(DIE (" in lines[k]: break
        if re.search(r"# %s\b" % attr, lines[k]): return k
    raise KeyError((die, attr))

def die_of(tag, name=None, nth=0):
    hits = []
    for k, l in enumerate(lines):
        m = re.search(r"\(DIE \(0x([0-9a-f]+)\) %s\)" % tag, l)
        if not m: continue
        body = []
        for x in lines[k + 1:]:
            if "(DIE (" in x or "end of children" in x: break
            body.append(x)
        if name is None or any(('"%s\\0"' % name) in x or ('"%s"' % name) in x for x in body): hits.append(int(m.group(1), 16))
    return hits[nth]

REC, INT, ALIAS, BITS, UINT = die_of("DW_TAG_structure_type", "rec"), die_of("DW_TAG_base_type", "int"), die_of("DW_TAG_typedef"), die_of("DW_TAG_structure_type", "bits"), die_of("DW_TAG_base_type", "unsigned int")
ARR, PTR = die_of("DW_TAG_array_type"), die_of("DW_TAG_pointer_type")
SUB = die_of("DW_TAG_subrange_type")
MEM_A, MEM_X = die_of("DW_TAG_member", "a"), die_of("DW_TAG_member", "x")
VAR = {n: die_of("DW_TAG_variable", n) for n in ("r", "t", "arr", "bf", "p")}
cases = {
    "self_member":   [(MEM_A, "DW_AT_type", ".long 0x%x" % REC)],                     # a record that holds itself
    "self_typedef":  [(ALIAS, "DW_AT_type", ".long 0x%x" % ALIAS)],                   # an alias of itself
    "self_array":    [(ARR, "DW_AT_type", ".long 0x%x" % ARR)],                       # an array of itself
    "self_pointer":  [(PTR, "DW_AT_type", ".long 0x%x" % PTR)],
    "array_of_rec_self": [(ARR, "DW_AT_type", ".long 0x%x" % REC), (MEM_A, "DW_AT_type", ".long 0x%x" % ARR)],
    "huge_count":    [(SUB, "DW_AT_upper_bound", ".byte 0xff")],
    "huge_base":     [(INT, "DW_AT_byte_size", ".byte 0xff")],
    "zero_base":     [(INT, "DW_AT_byte_size", ".byte 0x0")],
    "odd_base":      [(INT, "DW_AT_byte_size", ".byte 0x3")],
    "bad_encoding":  [(INT, "DW_AT_encoding", ".byte 0x7f")],
    "float_int":     [(INT, "DW_AT_encoding", ".byte 0x4")],
    "bit_size_big":  [(MEM_X, "DW_AT_bit_size", ".byte 0xc8")],
    "bit_off_big":   [(MEM_X, "DW_AT_bit_offset", ".byte 0xf0")],
    "bit_bytes_0":   [(MEM_X, "DW_AT_byte_size", ".byte 0x0")],
    "bit_bytes_big": [(MEM_X, "DW_AT_byte_size", ".byte 0xff")],
    "bit_type_rec":  [(MEM_X, "DW_AT_type", ".long 0x%x" % REC)],
    "bit_type_self": [(MEM_X, "DW_AT_type", ".long 0x%x" % BITS)],
    "member_far":    [(MEM_A, "DW_AT_data_member_location", ".byte 0xff")],
    "type_nowhere":  [(VAR["r"], "DW_AT_type", ".long 0x7ffffff0")],
    "type_mid_die":  [(VAR["r"], "DW_AT_type", ".long 0x%x" % (REC + 1))],
    "type_is_var":   [(VAR["r"], "DW_AT_type", ".long 0x%x" % VAR["t"])],
    "type_is_sub":   [(VAR["r"], "DW_AT_type", ".long 0x%x" % SUB)],
    "ptr_to_var":    [(PTR, "DW_AT_type", ".long 0x%x" % VAR["p"])],
    "rec_size_huge": [(REC, "DW_AT_byte_size", ".byte 0xff")],
    "rec_size_0":    [(REC, "DW_AT_byte_size", ".byte 0x0")],
}
for name, edits in cases.items():
    keep = list(lines)
    for die, attr, new in edits:
        k = find(die, attr)
        lines[k] = "\t" + new + "\t# was: " + lines[k].strip()
    open("%s/%s.s" % (out, name), "w").write("\n".join(lines))
    lines[:] = keep
    subprocess.check_call(["gcc", "-o", "%s/%s" % (out, name), "%s/%s.s" % (out, name)])
print(" ".join(cases))
