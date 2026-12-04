import re
src = open('../p3/mk.py', encoding='utf-8').read()
T = re.search(r"T = r'''(.*?)'''", src, re.S).group(1).strip('\n').split('\n')
n = 0
for i, t in enumerate(T):
    t = t.replace('\\n', '\n').replace('\\t', '\t')
    for j, s in enumerate(['<2026-11-12 Thu +1w>', '<2026-11-12 Thu 10:00 .+2d -1d>', '[2026-11-12 Thu +1w]']):
        body = t.replace('%s', s).replace('%%', '%')
        for v, txt in enumerate(['* WAIT a\n' + body + '\n', '* WAIT a\n' + body + '\nmore <2026-11-13 Fri +1d>\n', '* WAIT a\nSCHEDULED: <2026-11-10 Tue +1m>\n' + body]):
            p = 'c%03d_%d%s.org' % (i, j, 'abc'[v])
            open(p, 'w', encoding='utf-8', newline='').write(txt)
            open(p + '.cmd', 'w').write('0 r\n')
            n += 1
print(n)
