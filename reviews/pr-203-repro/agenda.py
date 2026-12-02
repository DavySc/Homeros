#!/usr/bin/env python3
"""Differential test of src/org's agenda (package 16) against Org's.

    org_agenda.py DRIVER N SEED     N random cases, fed to both
    org_agenda.py DRIVER DIR...     given cases

DRIVER is tests/org_agenda_drv.c built; Org runs as emacs -Q --batch with
tools/org_agenda.el.  A case is a directory: its .org files are the agenda
files and cmd says "NOW KEY [MATCH]".  Prints the first difference of each
failing case (kept in build/agenda-fail-N/) and "N differ"."""
import os, random, shutil, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
NOW = 29386530   # 2025-11-15 17:30 UTC, in minutes since 1970
DAY = NOW // 1440
NAMES = ['Thu', 'Fri', 'Sat', 'Sun', 'Mon', 'Tue', 'Wed']   # day 0 was a Thursday
KEYS = ['TODO', 'NEXT', 'WAIT', 'DONE', 'CANCELLED']
TAGS = ['work', 'home', 'urgent', 'x', 'ARCHIVE', '@me', 'a_b', 'é']


def date(r, d, c='<', time=True, extra=True):
    """a timestamp d days from today"""
    import datetime
    day = datetime.date(1970, 1, 1) + datetime.timedelta(days=d)
    s = c + day.isoformat() + (' ' + NAMES[d % 7] if r.random() < .95 else '')
    if time and r.random() < .35:
        h, m = r.randint(0, 23), r.choice([0, 0, 15, 30, 45, 5])
        s += ' %d:%02d' % (h, m) if r.random() < .3 else ' %02d:%02d' % (h, m)
        if r.random() < .25:
            s += '-%02d:%02d' % (min(h + r.randint(0, 3), 24), m)
    if extra and r.random() < .3:
        s += ' ' + r.choice(['+', '++', '.+']) + str(r.choice([0, 1, 1, 2, 3, 7])) + r.choice('dwmyh')
        if r.random() < .2:
            s += '/' + str(r.randint(1, 9)) + 'd'
    if extra and r.random() < .2:
        s += ' ' + r.choice(['-', '--']) + str(r.randint(0, 9)) + r.choice('dwmyh')
    return s + ('>' if c == '<' else ']')


def near(r):
    return r.randint(-12, 12) if r.random() < .9 else r.randint(-400, 400)


def stamp(r):
    k = r.random()
    if k < .55:
        return date(r, DAY + near(r), r.choice('<<<<['))
    if k < .8:
        d = DAY + near(r)
        return date(r, d, extra=False) + r.choice(['--', '-', '---']) + date(r, d + r.randint(0, 6), extra=False)
    return r.choice(['<2025-11-15>', '<2025-11-15 Sat 25:00>', '<2025-13-40 Fri>', '<2025-11-15 Sat',
                     '[2025-11-15 Sat]--[2025-11-17 Mon]', '<2025-11-15 Sat 10:00>--<2025-11-15 Sat 12:00>', '<2025-11-15 Sat 9am>'])


def title(r):
    words = ['Call', 'Bob', 'report', 'at', '10:00', '9am', '3pm', '12:30pm', '8:00-9:30', 'é', '日本語', '[#A]', '[#B]', '[#C]',
             '[#1]', ':x:', 'COMMENT', 'TODO', 'x:y', '[1/2]', '<2025-11-15 Sat 14:00>', '[[a][b]]', '24:30', '1:5', 'a12:30']
    return ' '.join(r.choice(words) for _ in range(r.randint(0, 4)))


def headline(r, level):
    s = '*' * level + ' '
    if r.random() < .7:
        s += r.choice(KEYS + KEYS[:3]) + ' ' * r.choice([1, 1, 1, 3])
    if r.random() < .25:
        s += r.choice(['[#A] ', '[#B] ', '[#C] ', '[#5] '])
    if r.random() < .05:
        s += 'COMMENT '
    s += title(r) or 'x'
    if r.random() < .4:
        s += r.choice([' ', '  ', '\t', '   ']) + ':' + ':'.join(r.choice(TAGS) for _ in range(r.randint(1, 3))) + ':'
    return s


def planning(r):
    parts = []
    for k in ['CLOSED', 'DEADLINE', 'SCHEDULED']:
        if r.random() < .4:
            parts.append(k + ': ' + (date(r, DAY + near(r), '[', extra=False) if k == 'CLOSED' else date(r, DAY + near(r))))
    r.shuffle(parts)
    return ' '.join(parts)


def body(r):
    lines = []
    for _ in range(r.randint(0, 4)):
        k = r.random()
        if k < .3:
            lines.append(r.choice(['', '  ', '- ']) + r.choice(['see ', 'meet ', '']) + stamp(r) + r.choice(['', ' x', ' at 10:00']))
        elif k < .45:
            lines.append(':LOGBOOK:')
            for _ in range(r.randint(1, 3)):
                if r.random() < .6:
                    d = DAY + near(r)
                    a = date(r, d, '[', time=False, extra=False)[:-1] + ' %02d:%02d]' % (r.randint(0, 22), r.randint(0, 59))
                    b = date(r, d, '[', time=False, extra=False)[:-1] + ' %02d:%02d]' % (r.randint(0, 23), r.randint(0, 59))
                    lines.append('CLOCK: ' + a + (('--' + b + ' =>  1:30') if r.random() < .85 else ''))
                    if r.random() < .3:
                        lines.append('- ' + r.choice(['a note', 'b', '-x', 'Done 10:00']))
                else:
                    lines.append('- State %-12s from %-12s %s' % ('"' + r.choice(KEYS) + '"', '"' + r.choice(KEYS) + '"',
                                                               date(r, DAY + near(r), '[', extra=False)))
            lines.append(':END:')
        elif k < .55:
            lines.append(':PROPERTIES:')
            if r.random() < .5:
                lines.append(':CATEGORY: ' + r.choice(['work', 'home', 'é', '', 'a b', 'longcategoryname']))
            if r.random() < .5:
                lines.append(':STYLE: habit')
            for _ in range(r.choice([0, 0, 1, 2])):
                lines.append(r.choice([':N: ', ':n: ', ':CATEGORY: ', ':ITEM: ', ':TODO: ']) + r.choice(['1', '2', '5', '1.5', 'nil', 'x', '', 'NEXT', '<2025-11-15 Sat>']))
            if r.random() < .2:   # an invalid effort makes Org's tags view fail (org-duration-to-minutes): not copied
                lines.append(':Effort: ' + r.choice(['1:00', '0:30', '2h', '1d']))
            lines.append(':END:')
        elif k < .62:
            lines.append('#+begin_src C\n' + stamp(r) + '\n#+end_src')
        elif k < .67:
            lines.append('# ' + stamp(r))
        elif k < .72:
            lines.append('CLOSED: ' + date(r, DAY + near(r), '[', extra=False))
        elif k < .76:
            lines.append('- State "DONE"       from "TODO"       ' + date(r, DAY + near(r), '[', extra=False))
        else:
            lines.append(r.choice(['text', 'x 10:00', '| a | ' + stamp(r) + ' |', ': ' + stamp(r), '#+CATEGORY: inner']))
    return lines


def org(r):
    lines = []
    if r.random() < .3:
        lines.append(r.choice(['#+CATEGORY: ' + r.choice(['cat', 'é', 'a-very-long-category']), '#+FILETAGS: :ft:',
                               '#+filetags: :ARCHIVE:', ':PROPERTIES:\n:CATEGORY: top\n:END:', '#+title: x']))
    if r.random() < .2:
        lines.append(stamp(r))
    level = 0
    for _ in range(r.randint(1, 8)):
        level = r.randint(1, level + 1) if level else 1
        lines.append(headline(r, level))
        p = planning(r)
        if p:
            lines.append(r.choice(['', '', '  ']) + p)
        if r.random() < .3 and not p:
            lines.append('SCHEDULED: ' + date(r, DAY + near(r)) + ' :PROPERTIES:')
        if r.random() < .15:
            lines.append(':PROPERTIES:\n:STYLE: habit\n:END:')
        lines.extend(body(r))
    return '\n'.join(lines) + ('\n' if r.random() < .9 else '')


def operand(r):
    k = r.random()
    if k < .3:
        return r.choice(['1', '2', '0', '-1', '1.5', '1e1', '.5', '3'])
    if k < .7:
        return '"' + r.choice(['NEXT', 'TODO', 'A', 'B', 'C', '1', 'work', 'habit', 'x', '', 'é', ':work:', 'Call', 'a12:30', '5']) + '"'
    return '"' + r.choice(['<today>', '<now>', '<tomorrow>', '<yesterday>', '<+2d>', '<-1w>', '<+3h>', '<+1m>', '<-1y>', '<2025-11-15>',
                           '[2025-11-16]', '<2025-11-17>', '<x>']) + '"'


def term(r):
    """a term of org-make-tags-matcher's language"""
    s = r.choice(['', '', '', '+', '-', ':', '&'])
    if r.random() < .55:
        return s + r.choice(TAGS + ['ft', 'nope', 'A\\-B'])
    name = r.choice(['LEVEL', 'CATEGORY', 'TODO', 'PRIORITY', 'STYLE', 'SCHEDULED', 'DEADLINE', 'CLOSED', 'TAGS', 'ALLTAGS',
                     'ITEM', 'N', 'level', 'Effort', 'category'])
    return s + name + r.choice(['=', '==', '<', '>', '<=', '>=', '<>', '!=', '/=']) + r.choice(['', '', '', '*']) + operand(r)


def matcher(r):
    """a random match for org-tags-view, without blanks (cmd splits at them)"""
    ors = ['&'.join(term(r) for _ in range(r.randint(1, 3))) if r.random() < .3 else ''.join(term(r) for _ in range(r.randint(1, 3)))
           for _ in range(r.choice([1, 1, 1, 2, 3]))]
    m = r.choice(['', '', '', '', '|']) + '|'.join(ors) + r.choice(['', '', '', '', '', '|'])
    if r.random() < .35:
        m += r.choice(['/', '//']) + r.choice(['', '!', '']) + '|'.join(r.choice(['NEXT', 'TODO', 'WAIT', 'DONE', '-DONE', '+WAIT', 'NEXT-TODO', 'x'])
                                                                     for _ in range(r.randint(0, 2)))
    if r.random() < .05:
        m = r.choice(['/!', '/TODO', 'work/', '"a/b"', 'x|', '|', 'a||b', 'a\\|b', '-'])
    return m


def gen(r, d):
    for i in range(r.choice([1, 1, 1, 2, 3])):
        with open(os.path.join(d, r.choice(['a', 'b', 'work', 'inbox', 'x.y'])[:5] + str(i) + '.org'), 'w', encoding='utf-8') as f:
            f.write(org(r))
    now = NOW + r.randint(-3000, 3000)
    key = r.choice(os.environ.get('AGENDA_KEYS', 'aaaaddtmM'))
    match = matcher(r) if key in 'mM' else ''
    if key in 'ad' and os.environ.get('ZZ_OFF') and r.random() < .7:
        match = str(r.choice([-365, -30, -21, -14, -8, -7, -6, -3, -1, 1, 2, 5, 6, 7, 8, 14, 21, 30, 365]))
    if key in 'mM' and os.environ.get('ZZ_BLANK') and r.random() < .5:
        match = r.choice(['ITEM="Call Bob"', 'work | home', 'work ', 'CATEGORY="a b"', 'work home', 'work& home', 'ITEM="Call Bob" /TODO', 'work / TODO', 'work /TODO|NEXT ', 'N=1 +work', 'N>1 | LEVEL=2', 'TODO="NEXT" | TODO="WAIT"', 'ITEM="x" ', '+work -home', 'work|home /! NEXT', 'LEVEL=1 /!', 'work\t', 'SCHEDULED<"<today>" ', 'DEADLINE>="<-1w>" +TODO="TODO"', matcher(r) + ' ' + matcher(r)])
    with open(os.path.join(d, 'cmd'), 'w') as f:
        f.write('%d %s %s\n' % (now, key, match))


def split(out):
    cases, name, buf = {}, None, []
    for line in out.decode('utf-8', 'replace').split('\n'):
        if line.startswith('== '):
            if name is not None:
                cases[name] = '\n'.join(buf)
            name, buf = line[3:], []
        else:
            buf.append(line)
    if name is not None:
        cases[name] = '\n'.join(buf)
    return cases


def run(driver, dirs):
    env = dict(os.environ, TZ='UTC')
    el = subprocess.run(['emacs', '-Q', '--batch', '-l', os.path.join(HERE, 'zz_agenda.el')] + dirs, capture_output=True, env=env, timeout=900)
    c = subprocess.run([driver] + dirs, capture_output=True)
    if c.returncode:
        sys.stderr.write(c.stderr.decode('utf-8', 'replace')[-3000:])
    return split(el.stdout), split(c.stdout)


ER = {}
ST = dict(n=0, err=0, none=0, entries=0, withentries=0)
def main():
    driver, args = sys.argv[1], sys.argv[2:]
    tmp = None
    if len(args) == 2 and args[0].isdigit():
        n, seed = int(args[0]), int(args[1])
        tmp = tempfile.mkdtemp()
        r = random.Random(seed)
        dirs = []
        for i in range(n):
            d = os.path.join(tmp, 'c%d' % i)
            os.mkdir(d)
            gen(r, d)
            dirs.append(d)
    else:
        dirs = args
    bad = 0
    for k in range(0, len(dirs), 200):
        part = dirs[k:k + 200]
        want, got = run(driver, part)
        for d in part:
            name = os.path.basename(d.rstrip('/'))
            w, g = want.get(name), got.get(name)
            ST['n'] += 1
            if w and w.startswith('!error'):
                kk = open(os.path.join(d, 'cmd')).read().split()[1] + ' ' + w.split('\n')[0][:70]
                ER[kk] = ER.get(kk, 0) + 1
            ST['err'] += bool(w and w.startswith('!error'))
            ST['none'] += w is None
            ST['key_' + open(os.path.join(d, 'cmd')).read().split()[1]] = ST.get('key_' + open(os.path.join(d, 'cmd')).read().split()[1], 0) + 1
            if w and not w.startswith('!error'):
                ST['entries'] += sum(1 for l in w.split('\n--\n')[1].split('\n') if l != '-') if '\n--\n' in w else 0
                ST['withentries'] += any(l != '-' for l in w.split('\n--\n')[1].split('\n')) if '\n--\n' in w else 0
            if w == g:
                continue
            if w is not None and w.startswith('!error') and g is not None and g.startswith('!error'):
                continue
            bad += 1
            keep = os.path.join('build', 'agenda-fail-%d' % bad)
            shutil.rmtree(keep, ignore_errors=True)
            shutil.copytree(d, keep)
            wl, gl = (w or '').split('\n'), (g or '').split('\n')
            i = next((i for i in range(max(len(wl), len(gl))) if i >= len(wl) or i >= len(gl) or wl[i] != gl[i]), 0)
            print('%s: line %d\n  org: %r\n  c:   %r' % (keep, i + 1, wl[i] if i < len(wl) else None, gl[i] if i < len(gl) else None))
    if tmp:
        shutil.rmtree(tmp)
    print(ST)
    for k in sorted(ER, key=ER.get): print(ER[k], k)
    print('%d differ' % bad)
    sys.exit(1 if bad else 0)


main()
