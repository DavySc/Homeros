#!/usr/bin/env python3
"""Differential test of src/org (package 16) against Org's own parser.

    org_conform.py [-f|-t|-s|-o|-b] DRIVER N SEED     N random org texts, fed to both
    org_conform.py [-f|-t|-s|-o|-b] DRIVER FILE...    given files
    org_conform.py -g                          writes src/org/entities.h and scripts.h

DRIVER is tests/org_drv.c built; Org runs as emacs -Q --batch with
tools/org_dump.el, or with -f, the colours: tools/org_faces.el, its faces
named as src/org shows them (FACES), or with -t, org-todo as cit and ciT
run it: tools/org_todo.el, on FILE.cmd's position and directions, or with
-s, what each line shows (orgfx_conceal): tools/org_show.el's runs, drawn
on a cell grid (shown), or with -o, where org-open-at-point goes from each
of FILE.cmd's positions: tools/org_open.el, or with -b, a source block's
header arguments and body and its results written: tools/org_babel.el.  Prints the first difference of each
failing text (the text is kept in build/org-fail-*.org) and "N differ"."""
import os, random, re, shutil, subprocess, sys, tempfile, unicodedata

HERE = os.path.dirname(os.path.abspath(__file__))
# links (org-activate-links): bracket, angle and plain ones, over lines, with backslashes
LINKS = ['[[a]]', '[[https://orgmode.org][Org *site*]]', '[[id:x-1][a note]]', '[[a][b\nc]]', '[[a\nb]]', '[[x\\]y]]',
         '[[x\\\\]]', '[[a][]]]', '[[a][b]', '[[]]', '[[a]', '[[file:a.org::*h][h]]', 'https://example.com/a_(b)', 'http://x.',
         'mailto:me@x.org', 'xhttps://a', 'file:a.org', 'doi:10.1/x', 'HTTP://x', '<https://x y>', '<mailto:a\n b>', '<id:',
         '[[a\n\nb]]', '[[a][x^{2}]]', '[[a][\\alpha]]', '=[[a]]=', '[[a][=b=]]', 'https://x.org/(a(b)c)', 'http://é', 'shell:ls|x',
         '[[a\\\\\\]b]]', '[[a\\\\\\\\]]', 'id:', '[[a][b\n- c]]', '<http://a\n\nb>', 'https://a.b/c-', 'http://a(b', 'https://a.b/c/',
         '<id:a\n >x>', 'http://ab\x7f', '[[a =b= c][d]]', '[[a ~b~ c][d]]', '[[a\\\\\\\\]b]]', '[[a\\\\\\\\]b][c]]', '[[a][\nCLOCK: [2026-11-22 ]]',
         '[[a\nb][c]]', '<id:x\n#+ab[ c]:>', 'x http://ab\f y'] + [
         t + ':ab' for t in ('bbdb bibtex docview doi elisp eww file file+emacs file+sys ftp gnus help http https id info irc mailto '
                             'mhe news rmail shell shortdoc w3m').split()]
# footnotes (org-activate-footnote-links): references, inline ones over lines, in links, LaTeX macros and fragments
FNS = ['[fn:1]', '[fn:a-b]', '[fn::inline (x)]', '[fn:n:inline [a] text]', '[fn:x: (open', '[fn:1:\n x]', '[fn:é]', '[FN:1]', '[fn:]',
       '[[fn:1]]', '[[a][[fn:1]]]', '\\cite{[fn:1]}', '\\cite[x]{[fn:2]}', '"[fn:1]"', '[fn:1:"a]"]', '[fn:1: ⟨x]⟩', '=a [fn:1: b=',
       '[fn:2:\n\n]', '[fn:x:<a]>', '[fn:1:{]', '"', '[fn:1:"]', '\\(x [fn:1]\\)', '\\[[fn:1]\\]', '$[fn:1]$', '$$[fn:1]$$',
       '$[fn:1] $', '$ [fn:1]$', '$[fn:1]$x', '\\alpha [fn:1]', '\\alpha{}[fn:1]', '[fn:1] a\n$\\cite{[fn:1]}.$ x', '$x.$', '=x y=\n[fn:1] c',
       '[fn:1] a\n== [[fn:1]] b', '[fn:1] a\n=c= =d\n[fn:1] y= z', '[fn:1] a\n$$x$$ [[fn:1]]', '[fn:1] a\n$;x$ [[fn:1]]',
       '[fn:1] a\n: [[fn:1]]', '[fn:1] a\nx \\cite*{[fn:1]}', '[fn:1][[a][\n)[fn::]]']
WORDS = ['a', 'b', 'x', 'TODO', 'DONE', 'NEXT', 'WAIT', 'CANCELLED', 'todo', 'COMMENT', '[#A]', '[#a]',
         '[#1]', '[#12]', '[#65]', ':a:', ':b:c:', '::', ':@x_1:', '[fn:1]', '*', '-', '+', '1.', 'a)',
         '|', '#', '#+', ':', '[', ']', '<2026-11-22 Sun>', '[2026-11-22 Sun 09:00]', 'é', 'λ', '→', '\u00a0', '\u3000', '\f', '\r',
         '[150%]', '[050%]', '@@a:b@@c:d@@', 'COMMENTx'] + LINKS + FNS
# above ASCII, Emacs's [[:word:]] and [[:alnum:]] differ: é both, ² and · word only, º alnum only, → € neither
U = ['é', '²', '·', 'º', '→', '€']


def uni(r):
    return ''.join(r.choice(U + ['a', '_', '-', '@']) for _ in range(r.randint(1, 3)))


def word(r):
    return r.choice(WORDS) if r.random() < .5 else ''.join(r.choice('ab xé:*-#+|[]') for _ in range(r.randint(1, 4)))


def text(r, k=3):
    return ' '.join(word(r) for _ in range(r.randint(0, k)))


def indent(r):
    return r.choice(['', '', '', ' ', '  ', '   ', '\t', ' \t', '    ', '      ', ' ' * r.randint(0, 12)])


def ts(r, c='['):
    if r.random() < .1:
        return '<%%(' + r.choice(['diary-float t 4 2', 'x', 'a)b', '']) + ')' + r.choice(['', ' 9:00', ' 9:00-10:30', ' x 10:00-11:00', ']', ' 39:30-10:00']) + '>'
    d = '%04d-%02d-%02d' % (r.choice([2026, 2026, 999, 12345]) % 10000, r.randint(0, 13), r.randint(0, 32))
    e = {'[': ']', '<': '>'}[c]
    if r.random() < .1:
        e = r.choice('[]<>')
    tail = ''.join(r.choice(['', ' Sun', ' Mon.', ' Sun', '  Sun', ' 9:00', ' 09:00', ' 19:30', ' 9:00-10:30', ' 123:45', '-11:00',
                             ' +1d', ' ++1w', ' .+1d', ' .+1d/3d', ' +2D', ' -2d', ' --3w', ' -1M', ' +1y/x', ' x]y', ' x', '+5h'])
                   for _ in range(r.randint(0, 3)))
    if tail and tail[0] != ' ' and r.random() < .7:
        tail = ' ' + tail
    t = c + d + tail + e
    if r.random() < .15:
        t += '--' + ts(r, r.choice('<['))
    return t


BLOCKS = ['src', 'SRC', 'example', 'quote', 'center', 'verse', 'export', 'comment', 'foo', 'src:']   # no regexp characters: see src/org/org.c's first comment


def line(r):
    return line_k(r, r.randint(0, 31))


def line_k(r, k):
    i = indent(r)
    if k == 0:
        return '*' * r.choice([1, 1, 2, 3]) + r.choice([' ', ' ', ' ', '', '\t']) + text(r, 5) + r.choice(['', ' :' + uni(r) + ':'])
    if k == 1:
        return i + ' '.join(r.choice(['SCHEDULED:', 'DEADLINE:', 'CLOSED:', 'scheduled:', 'xCLOSED:']) + r.choice([' ', '', '\t', '  ']) + ts(r, r.choice('<['))
                            for _ in range(r.randint(1, 3))) + r.choice(['', ' x', ' DEADLINE:'])
    if k == 2:
        return i + r.choice([':PROPERTIES:', ':properties:', ':END:', ':end:', ':LOGBOOK:', ':a-b_c:', ':é:', ':x:y:', ':' + uni(r) + ':'])
    if k == 3:
        return i + r.choice([':EFFORT: 0:12', ':STYLE: habit', ':ID:', ':a:b', ':x+: 1', ': x', ':', ':A:\tb', ':k: |<5>| x'])
    if k == 4:
        return i + r.choice(['CLOCK: ', 'clock: ', 'CLOCK:\t']) + r.choice([
            ts(r) + '--' + ts(r) + ' =>  1:30', ts(r), ts(r) + ' x', '=> 0:10', ts(r) + '--' + ts(r), ts(r) + '--' + ts(r) + ' => 1:3',
            ts(r, r.choice('<[')) + r.choice([' => 1:30 ', ' =>  x y', ' => ', '=> 2:00', ' => 1:30\f'])])
    if k == 5:
        return i + r.choice(['# ', '#', '#x ']) + text(r)
    if k == 6:
        return i + '#+' + r.choice(['NAME', 'name', 'CAPTION', 'CAPTION[x y]', 'RESULTS', 'RESULTS[ab]', 'ATTR_HTML',
                                    'attr_latex', 'HEADER', 'TBLNAME', 'TITLE', 'a:b', 'x[y]', 'CALL', 'TBLFM', 'STARTUP', 'caption[a]: b]']) + r.choice([':', ': ', '', ' :']) + text(r)
    if k in (7, 8):
        b = r.choice(BLOCKS)
        return i + r.choice(['#+begin_', '#+BEGIN_', '#+end_', '#+END_']) + b + r.choice(['', ' ', ' python -n 3 :var x=1'])
    if k == 9:
        return i + r.choice(['#+BEGIN: clocktable :scope file', '#+begin: x', '#+BEGIN:', '#+END:', '#+end', '#+END'])
    if k in (10, 11, 12):
        return i + r.choice(['-', '+', '*', '1.', '2)', '10.', 'a.', '-', '-']) + r.choice([' ', ' ', '  ', '\t', '']) + r.choice(['', '', '[ ] ', '[X] ', '[x] ', '[-] ', '[@3] ', '[@start:2] ']) + text(r) + r.choice(['', '', ' :: ' + text(r), ' ::', ':: x'])
    if k == 13:
        return i + r.choice(['|', '| a | b |', '|-', '|---+---|', '| x', '+--+--+', '+--+', '| a |\t', '| <c> |'])
    if k == 14:
        return i + r.choice(['#+TBLFM: $2=$1', '#+tblfm: x', '#+TBLFM:'])
    if k == 15:
        return i + r.choice([': x', ':', ':  y', ':x'])
    if k == 16:
        return i + r.choice(['-----', '------  ', '----', '- - - - -'])
    if k == 17:
        return r.choice(['%%(diary-anniversary 1 1 2000)', '%%x', ' %%(x)'])
    if k == 18:
        return r.choice(['[fn:1] ', '[fn:a-b] ', '[FN:x]', '[fn:] ', '[fn:1]', '[fn:' + uni(r) + '] ']) + text(r)
    if k == 19:
        return i + r.choice(['\\begin{equation}', '\\end{equation}', '\\begin{align*} x', '\\end{align*}', '\\begin{x}\\end{x}', '\\BEGIN{x}'])
    if k in (20, 21, 22, 23):
        return ''
    if k == 24:
        return i
    return i + text(r, 6)


# lines for the colours: Org's font-lock reads these by regexp, anywhere
FACE_LINES = ['| a | :=$1+1 |', '| # | x |', '| $ | a=1 |', '|<l5>| x |', '| <r> |', '|=x|', '| x | =y | z', '| * |', '| ! | x | y |',
              '#+TITLE: x', '#+author: me', '#+date:', '#+subtitle:  s ', '#+email x', '#+CAPTION[a]: b', '#+caption: x', '#+captionx',
              '#+caption[a]x', '#+title_x: y', '# x', '#', '#+', '#x', '#+begin:', '#+begin_', '#+BEGIN_SRC c', '#+end_src_x',
              '#+END_SRCx', '#+end_src:y', '*\tx', '*', '- [3/3] x', 'a [100%] b', '[2/3]', '[/] [%]', '[03/3]', '- term :: desc',
              '-   :: x', '  * a :: b', '+ x::y :: z', '- [@3] [X] x', '- [@start:2] [ ] y', 'a. [-] z', '10) [X]', '* x :ARCHIVE:',
              '* COMMENT x', '* TODO COMMENT', '* [#A] COMMENT y', '** DONE x  ', '* TODO\tx', '*[#B] x', '* x [#C] y', '* NEXT',
              '* CANCELLED  done  :t:', 'see DEADLINE: x', 'aCLOCK: x', 'éSCHEDULED:', ':a: b', ':a:b:', ':x::', ': v', ':a:\fb',
              '<%%(x)> <%%(y z)>', '&%%(a)', 'x <2026-01-02 Fri>--<2026-01-03 Sat> y', '<2026-01-02>---<2026-01-03>',
              '<2026-01-02>----<2026-01-03>', '[2026-01-02 Fri 10:00]', '[<2026-01-02 Fri>]',
              '@@html:<b>@@ x @@latex:y@@', '@@a-b:@@@@', '@@:x@@', '@@X:y@@', '****** six', '******* seven :t:', '******** DONE eight',
              '********* nine', '*** TODO [#B] three :a:b:', '**** WAIT x [50%]']


def line_f(r):
    return indent(r) * (r.random() < .2) + r.choice(FACE_LINES) if r.random() < .3 else line(r)


def gen_faces(r):
    return '\n'.join(line_f(r) for _ in range(r.randint(1, 30))) + r.choice(['\n', ''])


# Org's faces as src/org names them (tests/org_drv.c -f); None: no colour
FACES = dict({'org-level-%d' % i: 'markup.heading.%d' % i for i in range(1, 7)}, **{
    'org-level-7': 'org.level.7', 'org-level-8': 'org.level.8', 'org-todo': 'org.todo',
    'org-checkbox-statistics-todo': 'org.todo', 'org-done': 'comment', 'org-headline-done': 'comment',
    'org-checkbox-statistics-done': 'comment', 'org-meta-line': 'comment', 'font-lock-comment-face': 'comment',
    'org-document-info-keyword': 'comment', 'org-archived': 'comment', 'org-priority': 'org.priority',
    'org-tag': 'org.tag', 'org-special-keyword': 'keyword', 'org-property-value': None, 'org-date': 'org.date',
    'org-sexp-date': 'org.date', 'org-drawer': 'org.drawer', 'org-table': 'org.table', 'org-table-row': 'org.table',
    'org-formula': 'org.formula', 'org-checkbox': 'org.checkbox', 'org-list-dt': 'org.checkbox',
    'org-code': 'markup.raw', 'org-document-title': 'markup.heading', 'org-document-info': 'org.info',
    'org-block': 'org.block', 'org-block-begin-line': 'org.block.line', 'org-block-end-line': 'org.block.line',
    'org-link': 'markup.link.url', 'org-footnote': 'markup.link.label'})


def runs(lines, names):
    """'begin end face' lines as runs of one face, faces renamed by names"""
    out = []
    for l in lines:
        a, b, f = l.split(' ')
        f = names.get(f, '?' + f) if names else f
        if f is None:
            continue
        if out and out[-1][1] == a and out[-1][2] == f:
            out[-1][1] = b
        else:
            out.append([a, b, f])
    return [' '.join(x) for x in out]


def planning(r):
    return '* ' + text(r, 2) + '\n' + line_k(r, 1) + '\n' + '\n'.join(line_k(r, 4) for _ in range(r.randint(0, 3)))


def gen(r):
    if r.random() < .3:   # headlines with planning and clock lines, where Org reads their timestamps
        return '\n'.join(planning(r) for _ in range(r.randint(1, 6))) + r.choice(['\n', ''])
    return '\n'.join(line(r) for _ in range(r.randint(1, 30))) + r.choice(['\n', '\n', '', '\n\n', '\n  '])


def gen_open(r):
    """notes full of links and footnotes and what they point at (headlines,
    custom ids, targets, names, definitions), among the other objects Org's
    lexer reads (markup, dates, entities, scripts, macros, cookies, inline
    calls, citations), glued or apart, in every element that holds them"""
    heads = ['Head one', 'head  one', 'Lattice', 'Order theory', 'x', 'COMMENT Hidden', 'TODO Task', 'NEXT Lattice', 'DONE [#A] x', 'A [1/2] b', 'Lattice :tag:']
    refs = ['[[%s]]' % h for h in ('Head one', 'head one', 'Lattice', 'Order theory', 'Order\n theory', 'x', 'Hidden', 'Task',
                                    'A b', 'tgt', 'Tgt', 'name', 'nope', 'fn:1', '1')] + \
           ['[[*Lattice]]', '[[*Head one][the head]]', '[[*nope]]', '[[#cid]]', '[[#nope]]', '[[#CID]]', '[[(ref)]]', '[[(nope)]]',
            '[[file:b.org::*X]]', '[[file:b.org]]', '[[./b.org::tgt]]', '[[b.org]]', '[[https://orgmode.org][Org]]', 'https://x.org/a',
            '<mailto:me@x.org>', '[[id:abc]]', 'doi:10.1/x', '[[radio]]', 'radio', '[[Lattice][desc *b*]]', '*[[tgt]]*', '=[[tgt]]=',
            '~[[tgt]]~', '[[tgt][=v=]]', '[fn:1]', '[fn:n]', '[fn:nope]', '[fn::inline]', '[fn:m: inline def]', 'src_c{[[tgt]]}',
            '\\(x [[tgt]]\\)', '$[[tgt]]$', '[[a\nb]]', 'x[[tgt]]y', '[[tgt]]]', '[[ tgt ]]', '[[Head  one]]']
    marks = ['*b*', '/i/', '_u_', '+s+', '~c~', '=v=', 'x^2', 'a_{b [[tgt]]}', 'a_b', 'x^{[[tgt]]}', '\\alpha', '\\alpha{}', '\\_ ',
             '$x$', '$$x$$', '\\(a\\)', '\\[b\\]', '\\frac{1}{2}', '@@html:<b>@@', '{{{m(a, [[tgt]])}}}', '{{{m}}}', '[1/2]',
             '[%]', '[50%]', 'call_f()', 'call_f[:x](y)[:z]', 'src_c[:x]{y}', '[cite:@k]', '[cite/t:see @k; @j]', '[cite:]',
             '<2026-11-27 Fri>', '[2026-11-27 Fri 10:00]', '<2026-11-27>--<2026-11-28>', '<%%(diary-float t 4 2)>', '\\\\',
             '*[[tgt]] b*', '/a [fn:1]/', '_[[Lattice]]_', '+[[x]]+', '*a /b [[tgt]]/*', '[[tgt][a *b* [[x]]]]', '[[tgt][[[x]]]]',
             '[[https://x.org][<https://y.org>]]', 'https://x.org/(a)', 'http://x.org/a_(b)', 'file:b.org::*X', '<file:b.org>',
             '<<<Order theory>>>', 'Order theory', 'order  theory', 'xradio', 'radio:', '(radio)', '[fn::a *b* [[tgt]]]', '[fn:m:a]',
             '*', '_', '=', '<<', '[[', ']]', '@@', '{{{', '$', '\\', '\\ ', '[fn:', '<', '[cite:@k', ' ',
             'ssh://h/x', '(ssh://h/(a)b)', '[sftp://h]', 'tel:12', 'HTTPS://X.ORG', 'www.x.org', 'me@x.org', '<me@x.org>', 'a:b@c.d',
             '<URL:http://x>', '<url:me@x.org>', '<URL:www.x>', '<URL:ftp.x>', '<URL:comp.x>', '<URL:a"b\\c>', '<URL:x>', '<URL:', '[[HTTPS://x]]', 'FILE:b.org', 'File+Sys:b', '<2026-11-27>-[2026-11-28]', '[2026-11-27]---<2026-11-28 x>', '<2026-11-27>----<2026-11-28>', 'http://a(b', '<URL:tel:"\\x>', '<URL:http://a(b>']
    words = refs + marks + ['see', 'and', 'a', '<<tgt>>', '<<<radio>>>', '<<<radio>>>', 'radio']

    def para(n):
        out = []
        for _ in range(n):
            w = r.choice(words)
            out.append(w if not out or r.random() < .7 else out.pop() + w)
        return ' '.join(out)
    out = []
    for _ in range(r.randint(1, 4)):
        out.append('*' * r.choice([1, 1, 2]) + ' ' + r.choice(heads + [r.choice(refs), para(2), para(1) + ' :tag:x:']))
        if r.random() < .2:
            out.append(r.choice(['SCHEDULED: <2026-11-27 Fri>', 'DEADLINE: <2026-11-28> SCHEDULED: [2026-11-27]', 'CLOSED: [2026-11-27 Fri 10:00]']))
        if r.random() < .3:
            out += [':PROPERTIES:', r.choice([':CUSTOM_ID: cid', ':CUSTOM_ID: other', ':custom_id: cid']), ':END:']
        for _ in range(r.randint(0, 5)):
            k = r.random()
            if k < .5:
                out.append(para(r.randint(1, 5)))
            else:
                out.append(r.choice(['<<tgt>>', ' <<Tgt>> x', '#+NAME: name', '#+name: name', '| ' + r.choice(refs) + ' | x |',
                                     '- ' + r.choice(refs), '- tag :: ' + r.choice(refs), '[fn:1] The definition.', '[fn:n] ' + r.choice(refs),
                                     '# ' + r.choice(refs), '#+begin_src c', 'x; // (ref:ref)', '#+end_src', ': ' + r.choice(refs),
                                     '#+begin_quote', '#+end_quote', '#+CAPTION: ' + r.choice(refs), '', '  ' + r.choice(refs),
                                     '#+CAPTION[' + para(1) + ']: ' + para(2), '| ' + para(2) + ' | ' + para(1), '|-+-|',
                                     '- [ ] ' + para(2), '1. [@3] ' + para(2), '- ' + para(1) + ' :: ' + para(2), '#+begin_verse',
                                     '#+end_verse', 'CLOCK: [2026-11-27 Fri 10:00]--[2026-11-27 Fri 11:00] =>  1:00',
                                     ':PROPERTIES:', ':END:', ':x: ' + para(1), '#+TITLE: ' + para(2), '#+begin_example',
                                     'a (ref:ref)', '#+end_example', '[fn:2] ' + para(2), para(2) + ' \\\\', '#+begin_comment', '#+end_comment',
                                     '#+A: [[https://x.org/a][one\n#+B: x\n#+C: two]] y', '# <https://x.org/a\n# b\n# c>']))
    return r.choice(['', '', '', '\n\n']) + '\n'.join(out) + r.choice(['\n', '', '\n '])   # blanks before the first element; after the last


def ts_todo(r, open_='<'):
    day = r.randint(12, 28)
    hm = r.random() < .4
    t = '%s2026-11-%02d' % (open_, day) + r.choice([' ' + 'ThuFriSatSunMonTueWed'[3 * ((day - 19) % 7):][:3], ' Thu', '', '  Mon'])
    if hm:
        t += r.choice([' 10:00', ' 9:30', ' 17:30', ' 18:00-19:15', ' 23:50'])
    rep = r.choice(['', '+1d', '++1w', '.+2d', '+1m', '+1y', '+0d', '.+1d/3d', '+2w', '++2d', '.+1m', '+3h'] +
                   (['+2h', '.+1h'] + (['++3h'] if day == 19 else []) if hm else []))
    if day < 13 and rep.startswith('++'):
        rep = '+1d'
    t += (' ' + rep if rep else '') + r.choice(['', '', ' -2d', ' --1d'])
    return t + {'<': '>', '[': ']'}[open_]


STEPS = 'rrl<>KJPp}{][uhtxTM*'   # tools/org_todo.el's keys


def gen_list(r):
    """a list for the checkbox and item commands: nesting, boxes of every
    kind, counters, tags, cookies on items, blank lines, drawers and blocks"""
    out = []
    for _ in range(r.randint(1, 6)):
        ind = r.choice(['', '', '  ', '  ', '    ', ' ', '\t', ' \t', '\t  ', '      \t'])   # tabs after spaces: tab stops (PR 200 review)
        bul = r.choice(['- ', '- ', '+ ', '1. ', '2) ', '* ', '-  '])
        box = r.choice(['', '[ ] ', '[ ] ', '[X] ', '[-] ', '[x] ', '[X]', '[@3] [ ] '])
        out.append(ind + bul + box + r.choice(['a', 'b [/]', 'c [%]', 'd :: e', 'f [0/0] g', '', 'h ~[/]~',
                                               'a [ ] b', 'a [X] c', 'b [-] d', 'a [@5] c']))   # M before them (PR 200 review)
        if r.random() < .2:
            out.append(r.choice(['', ind + '  more', ind + '   \tmore', ':LOGBOOK:\n- [ ] x\n:END:', '#+begin_quote\n- [ ] q\n#+end_quote',
                                 '#+begin_src c\n- [ ] s\n#+end_src', 'text']))
    return '\n'.join(out)


def gen_struct(r):
    """outlines for the structure commands: siblings and children at mixed
    levels, blank lines between and after them, priority cookies, lists"""
    out = []
    if r.random() < .3:
        out.append(r.choice(['text before', '', '#+TITLE: x', '- item']))
    for _ in range(r.randint(1, 8)):
        h = '*' * r.choice([1, 1, 2, 2, 2, 3, 3, 4]) + r.choice([' ', ' ', ' ', '  '])
        h += r.choice(['', '', 'TODO ', 'DONE ', 'NEXT', 'TODO']) + r.choice(['', '', '[#A] ', '[#B] ', '[#C] ', '[#a] ', '[#1] ', 'x [#B] y '])
        h += r.choice(['a', 'b c', '', 'x :tag:', 'é ü', 'tab\there', 'Lattice', 'p [/]', 'q [%]', 'r [1/3] s [50%]', '[0/0]', 'todo x',
                       '~[/]~ v', 'w :t[/]:'])
        out.append(h.rstrip(' ') if r.random() < .8 else h)
        for _ in range(r.choice([0, 0, 1, 2, 3])):
            out.append(r.choice(['body', '', '', '  indented', '- [ ] item', '- [X] done', '  - [-] sub', '1. one', '\tx',
                                 'SCHEDULED: <2026-11-20 Fri>', ':PROPERTIES:\n:A: 1\n:END:', '#+begin_src c\nint x;\n#+end_src',
                                 '*bold* text', '*not a heading', '**', '* ', ':PROPERTIES:\n:COOKIE_DATA: todo recursive\n:END:',
                                 ':PROPERTIES:\n:COOKIE_DATA: checkbox\n:END:', ':PROPERTIES:\n:ORDERED: t\n:END:',
                                 ':PROPERTIES:\n:COOKIE_DATA: recursive\n:END:', gen_list(r)]))
    return '\n'.join(out) + r.choice(['\n', '\n', '', '\n\n', '\n  ', '\n\n\n'])


def gen_todo(r):
    """entries for org-todo: keywords, planning, drawers, children, repeaters.
    No source blocks: when a new LOGBOOK lands inside one (after a stray
    :LOGBOOK: line there), org-indent-region re-indents the block's code in
    its language's mode and escapes it, which src/org does not copy (seed 5,
    1 of 10,000 texts)"""
    out = []
    for _ in range(r.randint(1, 5)):
        h = '*' * r.choice([1, 1, 2, 2, 3]) + r.choice([' ', ' ', '  '])
        k = r.choice(['', '', 'TODO ', 'NEXT ', 'WAIT ', 'DONE ', 'CANCELLED ', 'todo ', 'TODO  ', 'DONE\t', 'TODOx '])
        # "[#A] COMMENT" only where org-todo's regexps find the cookie too: after
        # anything else org-element calls the headline commented, they do not,
        # and Org drops text ("* TODOx [#A] COMMENT x", left: "* [#A] x")
        h += k + r.choice(['a', 'task b', '', 'x :tag:', '[#A] y', 'COMMENT z', '<2026-11-20 Fri +1w> c'] +
                          (['[#A] COMMENT x'] if k.strip() in ('', 'TODO', 'NEXT', 'WAIT', 'DONE', 'CANCELLED') and '\t' not in k else []))
        out.append(h.rstrip(' ') if r.random() < .8 else h)
        if r.random() < .5:
            k = r.sample(['SCHEDULED: ' + ts_todo(r), 'DEADLINE: ' + ts_todo(r), 'CLOSED: ' + ts_todo(r, '[')], r.randint(1, 3))
            out.append(r.choice(['', ' ', '  ']) + ' '.join(k) + r.choice(['', ' ']))
        if r.random() < .4:
            props = r.sample([':ORDERED: t', ':ORDERED: nil', ':LAST_REPEAT: [2026-11-01 Sun 10:00]', ':CUSTOM_ID: x',
                              ':ordered: t', ':Effort: 1:00', ':ORDEREDX: t', ':LAST_REPEAT:x: 1'], r.randint(0, 3))
            i = r.choice(['', '', '         ', ' \t'])
            out += [i + l for l in [':PROPERTIES:'] + props + [':END:']]
        if r.random() < .3:
            out += [r.choice([':LOGBOOK:', ':logbook:']), '- State "DONE"       from "TODO"       [2026-11-10 Tue 09:00]', ':END:']
        for _ in range(r.randint(0, 3)):
            out.append(r.choice(['text', '', '- item', 'see ' + ts_todo(r), ts_todo(r), '  ' + ts_todo(r, '['),
                                 ':NOTES:', ':END:', '#+begin_quote', '#+end_quote', 'SCHEDULED: ' + ts_todo(r),
                                 '| ' + ts_todo(r) + ' |', 'scheduled: ' + ts_todo(r), '  :LOGBOOK:', 'xCLOSED: ' + ts_todo(r, '['),
                                 'SCHEDULED: <2026-11-19 Thu 18:00-19:15 .+1h>', 'SCHEDULED: <2026-11-12 Thu +1d',
                                 'DEADLINE: <2026-11-12 Thu .+1w x', '  :LAST: <2026-11-12 Thu ++1d']))
    return '\n'.join(out) + r.choice(['\n', '\n', ''])


def script_table(tag):
    """Unicode's <super> or <sub> form of each character, as src/org/scripts.h:
    SUPERSCRIPT/SUBSCRIPT names first, then MODIFIER LETTER, then the lowest"""
    best = {}
    for c in range(0x80, 0x30000):
        d = unicodedata.decomposition(chr(c)).split()
        if len(d) == 2 and d[0] == tag:
            name = unicodedata.name(chr(c), '')
            rank = (0 if name.startswith(('SUPERSCRIPT', 'SUBSCRIPT')) else 1 if 'MODIFIER LETTER' in name or 'SUBSCRIPT' in name else 2, c)
            b = chr(int(d[1], 16))
            if b not in best or rank < best[b][0]:
                best[b] = (rank, chr(c))
    return {b: v[1] for b, v in best.items()}


SCRIPTS = {}


def one_cell(c):
    return len(c) == 1 and unicodedata.category(c) != 'Cf' and unicodedata.east_asian_width(c) not in 'WF'


def shown(t, runs):
    """the lines of t as a cell grid shows Org's runs: a composition as its
    one-cell character, invisible text hidden, a raised or lowered script as
    its characters' Unicode forms, as typed when one has none"""
    if not SCRIPTS:
        SCRIPTS.update(u=script_table('<super>'), d=script_table('<sub>'))
    hid, comp = bytearray(len(t)), {}
    runs = [l for l in runs if l]
    for l in runs:
        k, a, z, *c = l.split(' ', 3)
        a, z = int(a), int(z)
        if k == 'h':
            hid[a:z] = b'\1' * (z - a)
        elif k == 'c' and one_cell(c[0]):
            comp[a] = (z, c[0])
    for l in runs:
        k, a, z = l.split(' ', 3)[:3]
        a, z = int(a), int(z)
        if k not in 'ud':
            continue
        q, new = a, {}
        while q < z:
            if hid[q]:
                q += 1
                continue
            k2, ch = comp.get(q) or (q + len(t[q:q + 4].decode('utf-8', 'replace')[0].encode()), t[q:q + 4].decode('utf-8', 'replace')[0])
            if ch not in SCRIPTS[k]:
                break
            new[q] = (k2, SCRIPTS[k][ch])
            q = k2
        if q < z:
            for x in (a - 1, a, z - 1):   # the ^ or _ and the braces
                hid[x] = 0
        else:
            comp.update(new)
    out, p = bytearray(), 0
    while p < len(t):
        if hid[p] and t[p] != 10:   # a hidden newline stays: a cell grid keeps its lines (known difference)
            p += 1
        elif p in comp:
            out += comp[p][1].encode()
            p = comp[p][0]
        else:
            out.append(t[p])
            p += 1
    return out.decode('utf-8', 'replace').split('\n')


def brace_re():
    """org-create-multibrace-regexp "{" "}" 3 inside org-match-substring-with-braces-regexp"""
    nothing = r'[^{}]*?'
    r, nxt = nothing, r'(?:' + nothing + '{' + nothing + '})+' + nothing
    for _ in range(2):
        r, nxt = r + '|' + nxt, r'(?:' + nothing + '{' + nxt + '})+' + nothing
    return re.compile(r'(\S)([_^])(\{(?:' + r + r')\})')


SCRIPT = brace_re()


def long_script(t, runs):
    """org-raise-scripts takes a script over two newlines or more; src/org
    stops its braces at the second (known difference).  Or Org shows part
    of a script over one newline raised, where a block's lines took the
    first part's off: src/org shows a script over lines as typed"""
    p = 0
    while m := SCRIPT.search(t, p):
        n = m.group(3).count('\n')
        if n > 1:
            return True
        if n:
            nl, z = len(t[:m.group(3).index('\n') + m.start(3)].encode()), len(t[:m.end()].encode())
            if any(l[0] in 'ud' and nl < int(l.split()[1]) < z for l in runs if l):
                return True
        p = m.end() - (t[m.end():m.end() + 1] in ('_', '^'))
    return False


MATH = [r'\leq', r'\geq', r'\wedge', r'\vee', r'\top', r'\bot', r'\sqsubseteq', r'\sqcup', r'\bigvee', r'\alpha', r'\Alpha',
        r'\there4', r'\sup2', r'\frac12', r'\frac34x', r'\zwj', r'\nbsp', r'\foo', r'\leqx', r'\le', r'\_ ', '\\', r'\iff', r'\mid',
        'x^{2}', 'a_{i}', 'a_{b}^{c}', 'x^{n+1}', r'x^{\alpha}', r'x^{\alpha{}}', 'x^{{a}{b}}', 'x^{a{b}}', 'x^{}', 'x^{*b*}', 'x^2',
        'x_{i', 'x^{{{a}}}', 'x^{a}_{b}', 'é^{é}', ' ^{2}', 'x^{ab c}', 'x^{(1)}', '{}', '*b*', '/i/', '_u_', '+s+', '=v=', '~c~', '*a =b* c=', '/x ~y/ z~',
        '*', '/', '_', '+', '=', '~', '^', '{', '}', '(', '-', '|', 'é', '²', '\t', ':', '[x]', '[', '<2026-01-01 x^{2}>'] + LINKS + FNS


def gen_show(r):
    out = []
    for _ in range(r.randint(1, 6)):
        body = ''.join(r.choice(MATH) + r.choice(['', '', ' ', ' ', '{}']) for _ in range(r.randint(0, 8)))
        out.append(r.choice(['', '', '', '* ', '** TODO ', '# ', '#+TITLE: ', '#+begin_src c\n', '| ', ':PROP: ', '- ', '  ',
                             'CLOCK: ', '-----\n', '|---+---|\n', '#+begin_quote\n', ':x^{2}: ', ':a\\alpha{}x_{i}: ', ':*b*^{c}: ', '#+caption: ', '#+name: ', '*', '/', '**', '/ ', '= ', '%%(x) ', '++\n', '++']) + body + r.choice(['', '', ' |', ' :a:']))
    return '\n'.join(out) + r.choice(['\n', ''])


ARGS = [':dbconnection a', ':dbconnection b/c', ':dbbliss work', ':dbbliss "a b"', ':eval no', ':eval never-export', ':engine mssql',
        ':results silent', ':exports both', ':var x=(f :eval no)', ':var y="q :engine z"', ':cmdline "-x', ':eval', ':var z=[1 (2]', 'x', ':dbconnection  c ', '-n 3', ':a:b']


def gen_src(r):
    """source blocks with header arguments from everywhere Org takes them, and results to replace"""
    def args(k=3):
        return ' '.join(r.choice(ARGS) for _ in range(r.randint(0, k)))

    def prop():
        # Org joins key+'s value to the outer one's and reads both as one text: a bare word there is the last key's value
        return 'header-args' + r.choice(['', ':sql', ':sql', ':c']) + r.choice([': ', ': ', ': ', '+: :tangle no '])
    out = []
    for _ in range(r.randint(1, 5)):
        ind = r.choice(['', '', '', '  ', '    '])
        k = r.random()
        if k < .2:
            out.append('*' * r.randint(1, 3) + ' h')
            if r.random() < .7:   # one property of a name a drawer: Org reads key and key+ in one order, whatever theirs
                out += [':PROPERTIES:', ':' + prop() + args(), ':END:']
        elif k < .3:
            out.append('#+PROPERTY: ' + prop().replace(': ', ' ', 1) + args())
        elif k < .4:
            out.append(r.choice(['text', '', '- item', '- item\n', '#+RESULTS: n1', '#+results: n2\n: old', '\n| a |']))   # a table right under a result would become its last rows, and Org aligns both
        else:
            name = r.choice(['', '', '', 'n1', 'n2'])
            if name:
                out.append(ind + '#+NAME: ' + name)
            if r.random() < .3:
                out.append(ind + r.choice(['#+HEADER: ', '#+headers: ']) + args())
            out.append(ind + r.choice(['#+begin_src ', '#+BEGIN_SRC ']) + r.choice(['sql', 'sql', 'sql', 'c']) + r.choice(['', ' ' + args()]))
            out += [ind + r.choice(['select 1', ',* x', ',#+a', ',,* y', '', ', b', '/*', ',*/', '-- é']) for _ in range(r.randint(0, 3))]
            out.append(ind + '#+end_src')
            if r.random() < .6:
                out += [''] * r.randint(0, 2)
                out.append(ind + r.choice(['#+RESULTS:', '#+results:', '#+RESULTS[ab12]:', '#+RESULTS: ' + (name or 'n1')]))
                out.append(r.choice(['', ind + ': 1\n' + ind + ': 2', ind + '| a |\n' + ind + '| 1 |', ind + ':results:\n' + ind + ': m\n' + ind + ':end:',
                                     'text', ind + '#+begin_example\nx\n#+end_example', '[[file:a.png]]', '- a\n- b']))
            out += [''] * r.randint(0, 2)
    # Org writes a result on the line of a #+RESULTS: that ends the file; ours goes under it
    return '\n'.join(out) + ('\n' if 'RESULTS' in out[-1].upper() else r.choice(['\n', '\n', '']))


def gen_result(r):
    kind = r.choice('tmd')
    if kind != 't':
        return kind, ['x'] if kind == 'm' and r.random() < .5 else [r.choice(['a b', 'é', ': c']) for _ in range(r.randint(1, 4))]
    cols = r.randint(1, 4)
    return kind, ['\t'.join(r.choice(['1', '-2.5', '3e4', '0x1F', '1x', 'nan', '-inf', 'uinf', '36#aZ.', '0xG', '>5', '12:30', '', '', 'a', 'name', 'a|b', 'é', '日本', '-', '.', '1,5', 'inf1', '2026-12-27'])
                                for _ in range(cols)) for _ in range(r.randint(1, 5))]


def run(driver, files, w):
    def emacs(fs, secs):
        el = subprocess.run(['emacs', '-Q', '--batch', '-l', os.path.join(HERE, {'t': 'org_todo.el', 's': 'org_show.el', 'o': 'org_open.el', 'b': 'org_babel.el', 0: 'org_dump.el'}.get(w, 'org_faces.el'))] + fs,
                            capture_output=True, stdin=subprocess.DEVNULL, env=dict(os.environ, TZ='UTC'), timeout=secs)
        if el.returncode:
            sys.exit('emacs failed: ' + el.stderr[-2000:].decode('utf-8', 'replace'))
        return el.stdout
    try:
        out = emacs(files, 900)
    except subprocess.TimeoutExpired:   # Org hangs on some texts (M at 20 in "  - c\n\t  - [ ] d\n     \tmore\n- z\n"): each alone, a hang no answer
        out = b''
        for f in files:
            try: out += emacs([f], 60)
            except subprocess.TimeoutExpired: out += ('== %s\n!error timeout\n' % os.path.basename(f)).encode()
    c = subprocess.run([driver] + (['-' + w] if w in ('t', 's', 'o', 'b') else ['-f', str(w)] if w else []) + files, capture_output=True)
    if c.returncode:
        sys.exit('driver failed: ' + c.stderr[-2000:].decode('utf-8', 'replace'))

    names = {os.path.basename(f) for f in files}

    def split(out):
        d, cur = {}, None
        for l in out.split('\n'):
            if not l and cur is None:
                continue
            if l.startswith('== ') and l[3:] in names:   # a text's own line may start "== "
                cur = l[3:]
                d[cur] = []
            elif l or w in ('t', 's', 'b'):   # the texts org-todo leaves, blank lines and all
                d[cur].append(l)
        return d
    # bytes: a title may hold \r or \f, which text mode would take for line ends
    return split(out.decode('utf-8', 'replace')), split(c.stdout.decode('utf-8', 'replace'))


def cells(rows, fmt):
    """the C initialisers of rows, as many to a line as fit in 100 columns"""
    out, line = [], '\t'
    for r in rows:
        item = fmt(r) + ', '
        if len(line.expandtabs(8)) + len(item.rstrip()) > 100:
            out.append(line.rstrip())
            line = '\t'
        line += item
    return out + [line.rstrip()]


def tables():
    """src/org's two generated tables (-g)"""
    el = ('(progn (load (expand-file-name "tools/org_show.el")) (let (l) (dolist (e (append org-entities-user org-entities))'
          ' (when (and (consp e) (= (length (nth 6 e)) 1) (not (assoc (car e) l))) (push (cons (car e) (nth 6 e)) l)))'
          ' (dolist (x l) (princ (format "%s %s\n" (car x) (cdr x))))))')
    got = subprocess.run(['emacs', '-Q', '--batch', '--eval', el], capture_output=True, check=True).stdout.decode('utf-8')
    ents = sorted((l.split(' ', 1) for l in got.split('\n') if l), key=lambda r: r[0].encode())
    ents = [r for r in ents if re.fullmatch(r'[a-zA-Z]+|there4|sup[123]|frac[13][24]', r[0]) and len(r[1]) == 1]
    esc = lambda u: u.replace('\\', '\\\\').replace('"', '\\"')
    with open('src/org/entities.h', 'w') as g:
        g.write('\n'.join(['/* What org-pretty-entities shows for \\NAME: the entries of (append',
                            '   org-entities-user org-entities) (Org 9.8.7, with Davy\'s lattice symbols',
                            '   from tools/org_show.el) whose UTF-8 form is one character and whose name',
                            '   org-fontify-entities can match, the first of each name, sorted in byte',
                            '   order.  Generated by tools/org_conform.py -g. */',
                            'static const char *const entities[][2] = {']
                           + cells(ents, lambda r: '{ "%s", "%s" }' % (r[0], esc(r[1]))) + ['};', '']))
    with open('src/org/scripts.h', 'w') as g:
        g.write('\n'.join(['/* Unicode\'s superscript and subscript forms (decomposition <super> or',
                            '   <sub> of one character; SUPERSCRIPT/SUBSCRIPT names first, then',
                            '   MODIFIER LETTER, then the lowest code point), sorted by the character',
                            '   they stand for: how a cell grid shows what Org raises.  Generated by',
                            '   tools/org_conform.py -g, from the table its -s draws Org with. */',
                            'typedef struct { unsigned c; const char *s; } Script;']))
        for name, tag in (('sup', '<super>'), ('sub', '<sub>')):
            t = sorted(script_table(tag).items())
            g.write('\n'.join(['', 'static const Script %s[] = {' % name] + cells(t, lambda r: '{ 0x%X, "%s" }' % (ord(r[0]), r[1])) + ['};']))
        g.write('\n')


def main():
    if sys.argv[1] == '-g':
        return tables()
    faces = sys.argv[1] == '-f'
    todo = sys.argv[1] == '-t'
    show = sys.argv[1] == '-s'
    opens = sys.argv[1] == '-o'
    src = sys.argv[1] == '-b'
    if faces or todo or show or opens or src:
        del sys.argv[1]
    driver = sys.argv[1]
    os.makedirs('build', exist_ok=True)
    tmp = tempfile.mkdtemp()
    if len(sys.argv) == 4 and sys.argv[2].isdigit():
        n, seed = int(sys.argv[2]), int(sys.argv[3])
        r = random.Random(seed)
        files = []
        for i in range(n):
            p = os.path.join(tmp, 't%05d.org' % i)
            with open(p, 'w', encoding='utf-8', newline='') as g:
                t = (gen_faces if faces else (gen_struct if r.random() < .5 else gen_todo) if todo else gen_show if show else gen_open if opens else gen_src if src else gen)(r)
                g.write(t)
            if opens:   # org-open-at-point at 6 characters, most where an object or a link starts
                b = t.encode()
                at = [i for i, c in enumerate(b) if c in b'[<:h*/_+~=$\\@{^' and (c != 104 or b[i:i + 4] == b'http')] or [0]
                with open(p + '.cmd', 'w') as g:
                    g.write(' '.join(str(r.choice(at) + r.choice([0, 0, 1, 3]) if r.random() < .7 else r.randint(0, len(b))) for _ in range(6)) + '\n')
            if src:   # where a source block starts, most of the time
                at = [m.start() + 2 for m in re.finditer(rb'#\+begin_src|#\+NAME', t.encode(), re.I)] or [0]
                kind, lines = gen_result(r)
                with open(p + '.cmd', 'w', encoding='utf-8') as g:
                    g.write('%d %s\n%s\n' % (r.choice(at) if r.random() < .9 else r.randint(0, len(t.encode())), kind, '\n'.join(lines)))
            if todo:   # org-todo right or left, or a structure command, at a random character or before a [ (M there: PR 200 review), 1 to 4 times
                at = [i for i, c in enumerate(t) if c == '['] if r.random() < .3 else []
                with open(p + '.cmd', 'w') as g:
                    g.write('%d %s\n' % (len(t[:r.choice(at) if at else r.randint(0, len(t))].encode()), ''.join(r.choice(STEPS) for _ in range(r.randint(1, 4)))))
            files.append(p)
        print('org_conform: %d texts, seed %d' % (n, seed))
    else:
        files = sys.argv[2:]
    bad = errors = 0
    for k in range(0, len(files), 400):
        part = files[k:k + 400]
        # the colours are read in windows of w bytes, as the editor draws
        el, c = run(driver, part, random.Random(k).choice([7, 64, 1024, 8192]) if faces else 't' if todo else 's' if show else 'o' if opens else 'b' if src else 0)
        for p in part:
            name = os.path.basename(p)
            a, b = el.get(name), c.get(name)
            # org_todo.el: Org's own list structure was stale at a step, or it
            # deleted the user's text; that step and the ones after are Org's
            # bug, the text before them still compared
            k = next((k for k, l in enumerate(a or []) if l in ('!stale', '!lost')), None)
            bug = None
            if k is not None:
                bug = max([j + 1 for j, l in enumerate(a[:k]) if l.startswith('--') and j < k - 1] or [0])
                a = [l for l in a if l not in ('!stale', '!lost')]
            i = next((i for i, l in enumerate(a or []) if l.startswith('!error')), None)
            if i is not None and todo and any(re.search(r'[0-9]:(-|[0-9]{3})', l) for l in a[:i]):
                errors += 1   # Org's org-modify-ts-extra carries a range end's minutes once only, writes
                continue      # "18:-1395" for .+1h on a range with a delay, then fails to read it back
            if i is not None and todo:   # Org stopped: the text as it left it, then no more steps
                a, b = a[:i], (b or [])[:i]
                errors += 1   # the steps after are left out
            elif i is not None:
                errors += 1   # no answer from Org to compare with
                continue
            if faces or show:
                with open(p, 'rb') as t:
                    # Org stops dating the whole buffer at a date after "[";
                    # a live Emacs, which fontifies in chunks, does not
                    if re.search(rb'\[[<\[][0-9]{4}-[0-9]{2}-[0-9]{2}[] >]', t.read()):
                        errors += 1
                        continue
            if faces:
                a, b = runs(a or [], FACES), runs(b or [], None)
            if show:
                with open(p, 'rb') as t:
                    t = t.read()
                if long_script(t.decode('utf-8', 'replace'), a):
                    errors += 1
                    continue
                a = shown(t, a)
                while a and not a[-1]:
                    a.pop()
                while b and not b[-1]:
                    b.pop()
            if a == b:
                continue
            if bug is not None and a[:bug] == (b or [])[:bug]:   # differs only from Org's bug on: no answer
                errors += 1
                continue
            if opens:
                with open(p, 'rb') as t:
                    # a footnote definition after an affiliated keyword: Org's
                    # org-footnote-goto-definition looks for its label at the
                    # keyword and, not finding it, goes to a stale match's end
                    t = t.read()
                    if re.search(rb'^[ \t]*#\+[^ \t\n:]+:.*\n\[fn:', t, re.M):
                        errors += 1
                        continue

                # under a heading, off its line, Org's org-open-at-point takes
                # the tags from a stale match: tags, or a failed search, for offer
                def stale(x, y):
                    q = int(x.split()[0])
                    return (y.endswith(' offer') and (x.endswith(' tags') or 'error Search failed' in x) and
                            not re.match(rb'\*+ ', t[t.rfind(b'\n', 0, q) + 1:]))
                if len(a) == len(b) and all(x == y or stale(x, y) for x, y in zip(a, b)):
                    errors += 1
                    continue
            bad += 1
            if bad <= 5:
                keep = os.path.join('build', 'org-fail-' + name)
                for x in ['', '.cmd'] if todo or opens or src else ['']:
                    with open(p + x, 'rb') as f, open(keep + x, 'wb') as g:
                        g.write(f.read())
                a, b = a or ['(no output)'], b or ['(no output)']
                j = next((j for j in range(max(len(a), len(b))) if j >= len(a) or j >= len(b) or a[j] != b[j]), 0)
                print('%s (kept as %s): line %d\n  org: %s\n  ours: %s' % (
                    name, keep, j + 1, a[j] if j < len(a) else '(end)', b[j] if j < len(b) else '(end)'))
    print('%d of %d differ (no answer from Org on %d)' % (bad, len(files), errors))
    shutil.rmtree(tmp)   # the failing texts are kept in build/
    sys.exit(1 if bad else 0)


main()
