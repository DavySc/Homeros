#!/usr/bin/env python3
"""Random Db2 SQL PL scripts with known statement ends; compares split()'s cuts.
usage: gen.py N SEED [feature ...]   features: kwcol arr dot1 ifexists cmt labels kwparam"""
import random, subprocess, sys
N, SEED = int(sys.argv[1]), int(sys.argv[2])
F = set(sys.argv[3:])
R = random.Random(SEED)
XD = int(next((f[1:] for f in F if f[0] == "x" and f[1:].isdigit()), 3))
SD = int(next((f[1:] for f in F if f[0] == "s" and f[1:].isdigit()), 3))
KW = ["BEGIN", "IF", "LOOP", "REPEAT", "DO", "END", "CASE", "HANDLER", "WHILE", "FOR", "THEN", "ELSE", "ATOMIC"]
NAMES = ["A", "B", "QTY", "ITEM", "T1", "X_1", "N", "BEGIN_DATE", "END_DATE", "IFX", "DOZ", "CASES", "LOOPS", "ENDING", "É", "A$B", "C#"]
def pick(l): return R.choice(l)
def p(x): return R.random() < x
def name():
    r = R.random()
    if r < .08: return ['"' + pick(KW + ["a;b", 'q""x', "it's"]) + '"']
    if r < .2: return [pick(["S", "T", "N", "O"]), ".", pick(KW + NAMES)]
    if "kwcol" in F and r < .3: return [pick(["BEGIN", "IF", "LOOP", "REPEAT", "DO"])]
    return [pick(NAMES)]
def string(): return ["'" + pick(["a;b", "it''s; END", "BEGIN", "IF x THEN", "", "/* ", "-- x", "END IF;", "x"]) + "'"]
def expr(d=0):
    r = R.random()
    if d > XD or r < .3: return name() if p(.6) else [str(R.randint(0, 99))] if p(.6) else string()
    if r < .45: return expr(d + 1) + [pick(["+", "-", "*", "||", "/"])] + expr(d + 1)
    if r < .55: return ["("] + expr(d + 1) + [")"]
    if r < .7:
        t = ["CASE"] + (expr(d + 1) if p(.4) else [])
        simple = len(t) > 1
        for _ in range(R.randint(1, 2)): t += ["WHEN"] + (expr(d + 1) if simple else cond(d + 1)) + ["THEN"] + expr(d + 1)
        if p(.6): t += ["ELSE"] + expr(d + 1)
        return t + ["END"]
    if r < .78: return [pick(["REPEAT", "COALESCE", "MAX", "SUBSTR"]), "("] + expr(d + 1) + [","] + expr(d + 1) + [")"]
    if r < .86: return ["(", "SELECT"] + expr(d + 1) + ["FROM"] + name() + ["WHERE"] + cond(d + 1) + [")"]
    if "arr" in F and r < .93: return [pick(NAMES), "["] + expr(d + 1) + ["]"]
    if "dot1" in F and r < .96: return [str(R.randint(0, 9)) + "."]
    return [str(R.randint(0, 9)) + "." + str(R.randint(0, 9))]
def cond(d=0):
    r = R.random()
    if d > XD or r < .5: return expr(d + 1) + [pick(["=", "<>", "<", ">="])] + expr(d + 1)
    if r < .65: return cond(d + 1) + [pick(["AND", "OR"])] + cond(d + 1)
    if r < .75: return ["NOT", "("] + cond(d + 1) + [")"]
    if r < .85: return expr(d + 1) + ["IS", "NOT", "NULL"]
    return ["EXISTS", "(", "SELECT", "1", "FROM"] + name() + ["WHERE"] + cond(d + 1) + [")"]
def select():
    t = ["SELECT"] + expr()
    if p(.3): t += ["AS", pick(["BEGIN", "IF", "LOOP", "REPEAT", "DO"]) if "kwalias" in F else pick(NAMES)]
    if p(.4): t += [","] + expr()
    t += ["FROM"] + name()
    if p(.5): t += ["WHERE"] + cond()
    if p(.2): t += ["ORDER", "BY"] + expr(3)
    return t
def simple(inblock):
    r = R.random()
    if r < .2: return ["SET"] + name() + ["="] + expr()
    if r < .3: return ["INSERT", "INTO"] + name() + ["VALUES", "("] + expr() + [","] + expr() + [")"]
    if r < .4: return ["UPDATE"] + name() + ["SET"] + name() + ["="] + expr() + ["WHERE"] + cond()
    if r < .5: return ["DELETE", "FROM"] + name() + ["WHERE"] + cond()
    if r < .58: return select() if not inblock else select()[:2] + ["INTO", "V"] + select()[2:] if False else ["SELECT"] + expr() + ["INTO", "V", "FROM"] + name()
    if r < .66: return ["MERGE", "INTO", "T", "USING", "S", "ON"] + cond() + ["WHEN", "MATCHED", "THEN", "UPDATE", "SET"] + name() + ["="] + expr() + ["WHEN", "NOT", "MATCHED", "THEN", "INSERT", "VALUES", "("] + expr() + [")"]
    if r < .72: return ["CALL", "P", "("] + expr() + [")"]
    if r < .78: return ["SIGNAL", "SQLSTATE", "'75000'", "SET", "MESSAGE_TEXT", "="] + string()
    if "ifexists" in F and r < .86: return ["DROP", "TABLE", "IF", "EXISTS"] + name()
    if r < .9: return ["VALUES"] + expr() + ["INTO", "V"]
    if "more" in F and r < .93: return pick([["GET", "DIAGNOSTICS", "V", "=", "ROW_COUNT"], ["COMMIT"], ["ROLLBACK"], ["LOCK", "TABLE"] + name() + ["IN", "EXCLUSIVE", "MODE"], ["CLOSE", "C1"], ["OPEN", "C1"], ["FETCH", "C1", "INTO", "V"], ["PREPARE", "S1", "FROM"] + expr(2), ["EXECUTE", "IMMEDIATE"] + expr(2), ["GRANT", "SELECT", "ON"] + name() + ["TO", "PUBLIC"], ["WITH", "X", "AS", "("] + select() + [")"] + select(), ["SET", "(", "A", ",", "B", ")", "=", "("] + expr(2) + [","] + expr(2) + [")"], ["RESIGNAL"], ["TRUNCATE", "TABLE"] + name(), ["CREATE", "TABLE", "QTEMP", ".", "W", "(", "A", "INT", ")"], ["DROP", "TABLE"] + name(), ["DECLARE", "GLOBAL", "TEMPORARY", "TABLE", "W", "(", "A", "INT", ")", "WITH", "REPLACE"], ["COMMENT", "ON", "TABLE"] + name() + ["IS"] + string(), ["SAVEPOINT", "S1", "ON", "ROLLBACK", "RETAIN", "CURSORS"], ["RELEASE", "SAVEPOINT", "S1"]])
    if inblock and r < .95: return [pick(["LEAVE", "ITERATE"]), "L1"]
    return ["RETURN"] + (expr() if p(.5) else []) if inblock else ["COMMIT"]
def body(d):
    t = []
    for _ in range(R.randint(1, 3)): t += stmt(d + 1) + [";"]
    return t
def lab():
    return [pick(["L1", '"L 1"', "OUTER", "W_1"]), ":"] if "labels" in F and p(.25) else []
def stmt(d):
    r = R.random()
    if d > SD or r < .45: return simple(True)
    l = lab()
    tail = l[:1] if l and p(.5) else []
    if r < .58:
        t = l + ["BEGIN"] + (["NOT", "ATOMIC"] if p(.15) else ["ATOMIC"] if p(.15) else [])
        if p(.4): t += ["DECLARE", "V", "INTEGER", "DEFAULT"] + expr(2) + [";"]
        if p(.2): t += ["DECLARE", "C1", "CURSOR", "FOR"] + select() + [";"]
        if p(.35): t += ["DECLARE", pick(["CONTINUE", "EXIT"]), "HANDLER", "FOR"] + pick([["SQLEXCEPTION"], ["NOT", "FOUND"], ["SQLSTATE", "'23505'"], ["SQLEXCEPTION", ",", "SQLWARNING"]]) + stmt(d + 1) + [";"]
        return t + (body(d) if p(.9) else []) + ["END"] + tail
    if r < .7:
        t = ["IF"] + cond() + ["THEN"] + body(d)
        while p(.3): t += ["ELSEIF"] + cond() + ["THEN"] + body(d)
        if p(.4): t += ["ELSE"] + body(d)
        return t + ["END", "IF"]
    if r < .78:
        t = ["CASE"] + (expr(2) if p(.5) else [])
        s = len(t) > 1
        for _ in range(R.randint(1, 2)): t += ["WHEN"] + (expr(2) if s else cond(2)) + ["THEN"] + body(d)
        if p(.5): t += ["ELSE"] + body(d)
        return t + ["END", "CASE"]
    if r < .85: return l + ["WHILE"] + cond() + ["DO"] + body(d) + ["END", "WHILE"] + tail
    if r < .91: return l + ["FOR"] + ([] if "foras" in F and p(.5) else ["V", "AS"]) + (["C1", "CURSOR", "FOR"] if p(.5) else []) + select() + ["DO"] + body(d) + ["END", "FOR"] + tail
    if r < .96: return l + ["LOOP"] + body(d) + ["END", "LOOP"] + tail
    return l + ["REPEAT"] + body(d) + ["UNTIL"] + cond() + ["END", "REPEAT"] + tail
def param():
    n = pick(["BEGIN", "IF", "LOOP", "REPEAT", "DO"]) if "kwparam" in F and p(.3) else pick(NAMES)
    return [pick(["IN", "OUT", "INOUT"]), n, pick(["INTEGER", "VARCHAR(10)", "DECIMAL(9, 2)"])]
def routine():
    k = R.random()
    c = ["CREATE"] + (["OR", "REPLACE"] if p(.5) else [])
    if k < .45:
        t = c + ["PROCEDURE", (pick(["SET", "UPDATE", "CALL", "OPEN", "VALUES", "BEGIN", "IF"]) if "kwname" in F and p(.3) else pick(["P1", "LIB.P2", '"p 3"', "UPDATE_X", "SET_IT", "BEGIN_RUN", "LIB.SET"])), "("] + (param() + ([","] + param() if p(.4) else []) if p(.7) else []) + [")"]
        for o in R.sample([["LANGUAGE", "SQL"], ["DYNAMIC", "RESULT", "SETS", "1"], ["MODIFIES", "SQL", "DATA"], ["NOT", "DETERMINISTIC"], ["SPECIFIC", "P1X"], ["SET", "OPTION", "COMMIT", "=", "*NONE"], ["SET", "OPTION", "DBGVIEW", "=", "*SOURCE", ",", "DATFMT", "=", "*ISO"], ["CALLED", "ON", "NULL", "INPUT"]] + ([["COMMIT", "ON", "RETURN", "YES"], ["AUTONOMOUS"], ["SET", "OPTION", "OUTPUT", "=", "*PRINT", ",", "DECRESULT", "=", "(", "31", ",", "31", ",", "00", ")"], ["PROGRAM", "TYPE", "SUB"], ["OLD", "SAVEPOINT", "LEVEL"], ["CONCURRENT", "ACCESS", "RESOLUTION", "DEFAULT"]] if "more" in F else []) + ([["NOT", "NULL", "CALL"]] if "nullcall" in F else []), R.randint(0, 4)): t += o
    elif k < .7:
        t = c + ["FUNCTION", "F1", "("] + (param()[1:] if p(.7) else []) + [")", "RETURNS", "INTEGER"]
        for o in R.sample([["LANGUAGE", "SQL"], ["DETERMINISTIC"], ["NO", "EXTERNAL", "ACTION"], ["RETURNS", "NULL", "ON", "NULL", "INPUT"], ["NOT", "FENCED"]], R.randint(0, 3)): t += o
        if p(.4): return t + ["RETURN"] + expr()
    else:
        t = c + ["TRIGGER", "TR1", pick(["AFTER", "BEFORE"]), pick([["INSERT"], ["UPDATE"], ["UPDATE", "OF", "QTY"], ["DELETE"]]), "ON"] + name()[-1:]
        t = c + ["TRIGGER", "TR1"] + pick([["AFTER"], ["BEFORE"]] + ([["INSTEAD", "OF"], ["NO", "CASCADE", "BEFORE"]] if "more" in F else [])) + pick([["INSERT"], ["UPDATE"], ["UPDATE", "OF", "QTY"], ["DELETE"]] + ([["INSERT", "OR", "UPDATE", "OR", "DELETE"], ["DELETE", "OR", "UPDATE", "OF", "QTY", ",", "ITEM"]] if "more" in F else [])) + ["ON", pick(NAMES)]
        if p(.6): t += ["REFERENCING", "NEW", "AS", "N", "OLD", "AS", "O"] if "more" not in F or p(.5) else ["REFERENCING", "NEW", "ROW", "AS", "N", "NEW", "TABLE", "AS", "NT"]
        t += ["FOR", "EACH", pick(["ROW", "STATEMENT"])] + (["MODE", pick(["DB2SQL", "DB2ROW"])] if p(.5) else [])
        if p(.4): t += ["WHEN", "("] + cond() + [")"]
    return t + stmt(0)
def top():
    r = R.random()
    if r < .35: return routine()
    if r < .6: return stmt(0)
    if r < .8: return select()
    return simple(False)
def ws():
    if "cmt" in F and p(.12): return pick([" /* ; BEGIN /* nested END; */ IF */ ", " -- END; BEGIN it's\n", "/**/", "\n-- ;\n"])
    return pick([" ", " ", " ", "\n", "\t", "  "])
def glue(toks):
    s = ""
    for i, t in enumerate(toks):
        if i and not (t == "." or toks[i - 1] == "." or (t in "([" and toks[i - 1][-1].isalnum() and p(.7)) or t in ",)]"): s += ws()
        elif i and "cmtdot" in F and p(.03): s += "/* . */"
        s += t
    return s
scripts, wants = [], []
for _ in range(N):
    s, w = "", []
    for _ in range(R.randint(2, 4)):
        s += glue(top())
        if p(.1): s += ws()
        w.append(len(s))
        s += ";" + ws()
    scripts.append(s); wants.append(w)
out = subprocess.run(["./cuts"], input=("\0".join(scripts) + "\0").encode(), capture_output=True).stdout.decode().split("\n")
early = late = ref = refok = 0
bad = []
for s, w, o in zip(scripts, wants, out):
    r = o.startswith("R ")
    got = [int(x) for x in o.split()[r:]]
    wb = [len(s[:x].encode()) for x in w]
    if got and got[-1] == len(s.encode()): got.pop()
    e = [x for x in got if x not in wb]
    l = [x for x in wb if x not in got]
    if r:
        ref += 1; refok += not e and not l
        if "showref" in F: bad.append((len(s), "REFUSED " + ("(cut right)" if not e and not l else ""), s))
    elif e: early += 1; bad.append((len(s), "EARLY", s))
    elif l:
        late += 1
        if "showlate" in F: bad.append((len(s), "LATE", s))
for _, k, s in sorted(bad)[:int(next((f[4:] for f in F if f.startswith("show") and f[4:].isdigit()), 2))]:
    print(k); subprocess.run(["./cut"], input=s.encode()); print("----")
print(f"{N} scripts, {sum(map(len, wants))} statements: {early} cut early and run, {late} only cut late, {ref} refused whole by the net ({refok} of them cut right)")
