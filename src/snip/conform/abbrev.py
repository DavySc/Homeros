#!/usr/bin/env python3
"""Lean's abbreviations (\\alpha to α) as VS Code's Lean extension types them:
a transcription of lean4-unicode-input (vscode-lean4 99fbdb84,
lean4-unicode-input/src: AbbreviationProvider.ts, TrackedAbbreviation.ts,
AbbreviationRewriter.ts, Range.ts) driven as VSCodeAbbreviationRewriter
drives it, for one cursor.
usage: abbrev.py table abbreviations.json > src/snip/abbrev.h
       abbrev.py record abbreviations.json N SEED > src/snip/conform/abbrev.txt
abbreviations.json is that commit's lean4-unicode-input/src/abbreviations.json.
'table' writes the C table in the order JavaScript gives the JSON's keys
(Object.keys: integer keys first, rising, then the file's order), the order
findSymbolsByAbbreviationPrefix's stable sort breaks ties in.  'record'
writes N random cases (test_snip_abbrev replays them): keys typed in Insert
mode at the end of a line in a .lean buffer, and after each key the line
and the cursor's byte, as this model gives them.  Leaving Insert mode
replaces what is still tracked (lean.nvim's InsertLeave; VS Code has no
modes), the cursor on the last character of the line's text before it.
The model works in code points where VS Code works in UTF-16 units: every
change here covers whole code points, so the ranges meet alike."""
import json, random, sys

LEAD = '\\'
CURSOR = '$CURSOR'


def load(path):
    pairs = json.load(open(path, encoding='utf-8'), object_pairs_hook=list)
    num = lambda k: k.isdigit() and str(int(k)) == k and int(k) < 2**32 - 1
    return sorted((p for p in pairs if num(p[0])), key=lambda p: int(p[0])) + [p for p in pairs if not num(p[0])]


class Provider:
    def __init__(self, pairs):
        self.keys = [k for k, _ in pairs]
        self.sym = dict(pairs)

    def by_prefix(self, p):   # findSymbolsByAbbreviationPrefix: a stable sort by length
        return [self.sym[k] for k in sorted((k for k in self.keys if k.startswith(p)), key=len)]

    def replacement(self, a):   # findReplacementText
        if not a:
            return None
        m = self.by_prefix(a)
        if m:
            return m[0]
        r = self.replacement(a[:-1])
        return r + a[-1] if r else None


# Range: offset and length, offsetEnd the last point (offset + length - 1)
def end(o, n): return o + n - 1
def contains(o, n, p, l): return o <= p and end(p, l) <= end(o, n)


class Tracked:
    def __init__(self, prov, o):
        self.prov, self.o, self.text, self.finished = prov, o, '', False

    def range(self): return self.o - 1, len(self.text) + 1   # with the leader

    def unique_complete(self):
        return len(self.prov.by_prefix(self.text)) == 1 and self.text in self.prov.sym

    def change(self, p, l, s):   # processChange: (stop tracking, affected)
        n = len(self.text)
        if contains(self.o, n, p, l):
            self.finished = False
            if p > end(self.o, n):
                if not self.prov.by_prefix(self.text + s):
                    self.finished = True
                    return False, False
            self.text = self.text[:p - self.o] + s + self.text[p + l - self.o:]
            return False, True
        ro, rn = self.range()
        if end(p, l) < ro:
            self.o += len(s) - l
            return False, False
        if p > end(ro, rn):
            return False, False
        return True, False


class Editor:
    """One line, one cursor, the rewriter's text source"""

    def __init__(self, prov, line):
        self.prov, self.line, self.cur, self.tracked, self.quiet = prov, line, len(line), [], False

    def change(self, p, l, s):   # changeInput then triggerAbbreviationReplacement
        self.line = self.line[:p] + s + self.line[p + l:]
        if self.cur >= p + l:
            self.cur += len(s) - l
        elif self.cur > p:
            self.cur = p + len(s)
        affected = False
        for t in list(self.tracked):
            stop, aff = t.change(p, l, s)
            affected |= aff
            if stop:
                self.tracked.remove(t)
        if s == LEAD and not affected and not self.quiet:
            self.tracked.append(Tracked(self.prov, p + 1))

    def replace(self, ts):   # forceReplace, its selections as VS Code moves them with Vim installed
        if not ts:
            return
        for t in ts:
            self.tracked.remove(t)
        reps = []
        for t in ts:
            sym = self.prov.replacement(t.text)
            if sym:
                o, n = t.range()
                reps.append((o, n, sym.replace(CURSOR, '', 1), sym.find(CURSOR)))
        reps.sort()
        self.quiet = True
        shift, after = 0, []
        for o, n, s, c in reps:
            self.change(o + shift, n, s)
            after.append((o + shift, len(s), c))
            shift += len(s) - n
        self.quiet = False
        for o, n, c in after:
            if c >= 0 and self.cur == o + n:
                self.cur = o + c
                break

    def trigger(self):
        self.replace([t for t in self.tracked if t.finished or t.unique_complete()])

    def selection(self):   # changeSelections
        self.replace([t for t in self.tracked if not contains(*t.range(), self.cur, 0)])

    def key(self, k):
        if k == '<Tab>':
            self.replace(list(self.tracked))   # lean4.input.convert
            return
        if k == '<Esc>':
            self.replace(list(self.tracked))
            self.cur = max(self.cur - 1, 0)
            return
        if k == '<Left>':
            self.cur = max(self.cur - 1, 0)
        elif k == '<Right>':
            self.cur = min(self.cur + 1, len(self.line))
        elif k == '<BS>':
            if self.cur:
                self.change(self.cur - 1, 1, '')
                self.trigger()
        else:
            self.change(self.cur, 0, k)
            self.trigger()
        self.selection()


def table(pairs):
    c = lambda s: '"' + s.replace('\\', '\\\\').replace('"', '\\"') + '"'
    print('/* Lean\'s abbreviations: vscode-lean4 99fbdb84, lean4-unicode-input/src/\n'
          '   abbreviations.json, in Object.keys order (src/snip/conform/abbrev.py\n'
          '   table writes it) */')
    for k, v in pairs:
        print('{ %s, %s },' % (c(k), c(v)))


def record(prov, n, seed):
    rnd = random.Random(seed)
    chars = sorted(set(''.join(prov.keys)) - {LEAD, '\n', '\t'})
    for _ in range(n):
        e = Editor(prov, rnd.choice(['', 'x ', 'theorem t : ', 'λ']))
        print('case\t' + e.line)
        keys = []
        for _ in range(rnd.randint(1, 14)):
            r = rnd.random()
            if r < .2:
                ks = [LEAD]
            elif r < .35:
                ks = [LEAD] * (rnd.random() < .6) + list(rnd.choice(prov.keys))
            elif r < .45:
                ks = [rnd.choice(['<BS>', '<Left>', '<Right>'])]
            elif r < .5:
                ks = [' ']
            elif r < .55 and e.tracked:
                ks = ['<Tab>']
            else:
                ks = [rnd.choice(chars)]
            for k in ks:
                e.key(k)
                keys.append((k, e.cur, e.line))
        e.key('<Esc>')
        keys.append(('<Esc>', e.cur, e.line))
        for k, cur, line in keys:
            print('%s\t%d\t%s' % (k, len(line[:cur].encode()), line))


if __name__ == '__main__':
    if sys.argv[1] == 'table':
        table(load(sys.argv[2]))
    else:
        record(Provider(load(sys.argv[2])), int(sys.argv[3]), int(sys.argv[4]))
