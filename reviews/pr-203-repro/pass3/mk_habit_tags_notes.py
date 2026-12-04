import os, itertools
NOW = 29386530
n = 0
def case(name, org, cmd='a'):
    global n
    os.makedirs(name, exist_ok=True)
    open(name + '/a.org', 'w', encoding='utf-8').write(org)
    open(name + '/cmd', 'w').write('%d %s\n' % (NOW, cmd))
    n += 1
HAB = '\nSCHEDULED: <2025-11-10 Mon ++1w>\n:PROPERTIES:\n:STYLE: habit\n:END:\n'
# habit headings: text lengths around column 50 (prefix "  a:          " is 14 wide + "TODO " hmm), links, tags, wide chars
titles = []
for L in range(20, 44, 1):
    titles.append('x' * L)
for L in range(18, 40, 3):
    titles += ['x' * L + ' [[https://example.org/abcdef]]', 'x' * L + ' [[https://example.org/abcdef][desc here]]', 'x' * L + ' [[a][b]] [[c][d]]',
               'x' * L + '[[a][b]]y', 'x' * L + ' 漢字漢字', 'x' * L + ' é́ü', 'x' * L + ' [[a]', 'x' * L + ' [[a][b]', 'x' * L + ' ]] [[', 'x' * L + ' [[a][漢字漢]]',
               'x' * L + ' [[a\tb][c]]', 'x' * L + ' [[][b]]', 'x' * L + ' [[a][]]', 'x' * L + ' [[a][[[b]]]]', 'x' * L + ' [[a][b]][[c]]zzzzzzzzzz']
i = 0
for t in titles:
    for tags in ['', ' :home:', '   :a:b:', '\t:t:', ' :home: ', ' ::', ' :a: :b:', ' x:y:']:
        for kw in ['TODO ', 'TODO [#A] ']:
            if kw != 'TODO ' and i % 5: 
                i += 1; continue
            case('h%04d' % i, '* ' + kw + t + tags + HAB)
            i += 1
# FILETAGS
ft = ['a', ':a:', 'a b', 'a:b', ':a::b:', ':a: :b:', 'a:', ':a', '::', ':', '', ' ', 'a  b\tc:d', ':a:b: c', '::a::', 'a::b', ':a:::b:', 'a: :b', ': a :', 'ARCHIVE', ':x:ARCHIVE:', 'a :ARCHIVE', ':@w:é:_:%:', 'a-b', ':a b:', 'a\t', '\ta', ':a:\t:b:', 'a\x0cb', 'a\vb', ':: ::', 'A:a', ':a:a:', 'a a']
heads = ['* TODO h', '* TODO h :x:', '* TODO h ::', '* TODO h :a::b:', '* TODO h :x::', '* TODO h :::', '* TODO h :a:\n** TODO c :b:', '* TODO h : :', '* TODO h :x: :y:', '* TODO h ::x:']
i = 0
for f in ft:
    for h in heads:
        for cmd in ['t', 'm a', 'm x', 'm -a', 'M a|x|b', 'm ALLTAGS=":a:"', 'm TAGS=""', 'a']:
            if (i % 3) and cmd not in ('t',): 
                i += 1; continue
            org = '#+FILETAGS: ' + f + '\n' + h + '\nSCHEDULED: <2025-11-15 Sat>\n'
            case('f%04d' % i, org, cmd); i += 1
for j, pre in enumerate(['#+FILETAGS: :a:\n#+FILETAGS: b c\n', '#+filetags: a\n', '#+FILETAGS:a\n', '  #+FILETAGS: a\n', '#+FILETAGS: a\n\n#+FILETAGS:\n', '* h0\n#+FILETAGS: z\n', '#+FILETAGS: :a:\n#+FILETAGS: ::\n#+FILETAGS: :a:\n', '#+FILETAGS: ' + ':'.join('t%d' % k for k in range(40)) + '\n', '#+FILETAGS: ' + ' '.join(':' for k in range(20)) + '\n', '#+FILETAGS: ' + ':' * 30 + '\n','#+FILETAGS: a' + ':' * 30 + 'b\n']):
    for cmd in ['t', 'm a', 'a']:
        case('g%02d%s' % (j, cmd[-1]), pre + '* TODO h :x:\nSCHEDULED: <2025-11-15 Sat>\n', cmd)
# clock notes in log mode
i = 0
for h in ['h', 'h :t:', 'h ::', 'h :: x', 'h x ::', 'h :a:b:', 'h :a: ', 'h  :a:', 'h\t:a:', 'h :a: :b:', 'h a:b:', 'h :', 'h : :', 'h :a', 'h a:', ':t:', 'h :é:', 'h :a::b:', 'h :::', 'h [[a][b :c:]]', 'h :a :b:', 'TODO h :t:', 'h :t:  ', 'h :t:\t', 'h x: :y']:
    for note in ['', ' - note', ' - a :: b', ' -  n  ', ' - :x:', ' note', '  - n', ' - n :t:']:
        org = '* ' + h + '\n:LOGBOOK:\nCLOCK: [2025-11-15 Sat 09:00]--[2025-11-15 Sat 10:00] =>  1:00' + note + '\n:END:\n'
        case('l%04d' % i, org, 'a'); i += 1
        org = '* ' + h + '\nCLOCK: [2025-11-15 Sat 09:00]--[2025-11-15 Sat 10:00] =>  1:00\n' + note.lstrip(' ') + '\n'
        case('l%04d' % i, org, 'd'); i += 1
        org = '* DONE ' + h + '\nCLOSED: [2025-11-15 Sat 09:00]\n- State "DONE"       from "TODO"       [2025-11-15 Sat 09:00] \\\\\n ' + note + '\n'
        case('l%04d' % i, org, 'a'); i += 1
# every line gets tags aligned: non-habit kinds
i = 0
for t in ['x :a:', 'x   :a:b:', 'x\t:a:', 'x :a: ', 'x ::', 'x :a: :b:', ':a:', 'x:a:', 'x [[l][d]] :a:', 'x :a:\t', 'x  :é:', 'x :a::b:']:
    for body in ['SCHEDULED: <2025-11-15 Sat>', 'DEADLINE: <2025-11-17 Mon>', '<2025-11-15 Sat 10:00>', 'SCHEDULED: <2025-11-12 Wed>', 'CLOSED: [2025-11-15 Sat 08:00]', 'SCHEDULED: <2025-11-15 Sat 10:00-11:00>', '<2025-11-14 Fri>--<2025-11-16 Sun>']:
        for kw in ['TODO ', 'DONE ', '']:
            for cmd in ['a', 'd', 't', 'm a', 'M a']:
                if i % 4 and cmd != 'a': i += 1; continue
                case('a%04d' % i, '* ' + kw + t + '\n' + body + '\n', cmd); i += 1
print(n)
