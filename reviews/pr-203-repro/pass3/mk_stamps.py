import os, sys
NOW = 29386530
T = r'''%s
x %s y
=%s=
~%s~
*%s*
/%s/
_%s_
+%s+
*a %s b*
/a *%s* b/
~a %s b~
=a %s
%s=
~%s
a~
[[%s]]
[[a][%s]]
[[a][x %s y]]
[[%s][a]]
[[https://x.org][*%s*]]
https://x.org/%s
<https://x.org %s>
src_c{%s}
src_c[:x y]{%s}
$%s$
$$%s$$
\(%s\)
\[%s\]
<<%s>>
<<<%s>>>
@@html:%s@@
call_f(%s)
call_f[:x](%s)
{{{m(%s)}}}
[cite:@a %s]
[cite:%s]
[fn:: %s]
[fn:a: %s]
[fn:a] %s
a^{%s}
a_{%s}
a^%s
\alpha%s
%s\\
%s[[x]]
%s=a=
=a=%s
~a~ %s ~b~
[%s]
(%s)
"%s"
{%s}
'%s'
- %s
- [ ] %s
- %s :: x
- a :: %s
- ~%s~ :: x
1. [@3] %s
| %s |
| a | ~%s~ |
| =%s= | b |
|%s
| <l> | %s |
|-%s
: %s
# %s
#%s
#+TITLE: %s
#+CAPTION: %s\nx
#+CAPTION: ~%s~\nx
#+CAPTION[%s]: a\nx
#+NAME: %s\nx
#+ATTR_HTML: %s\nx
#+TBLFM: %s
#+begin_example\n%s\n#+end_example
#+begin_quote\n%s\n#+end_quote
#+begin_quote\n~%s~\n#+end_quote
#+begin_center\n%s\n#+end_center
#+begin_verse\n%s\n#+end_verse
#+begin_verse\n  ~%s~\n#+end_verse
#+begin_src c\n%s\n#+end_src
#+begin_export html\n%s\n#+end_export
#+begin_comment\n%s\n#+end_comment
#+begin_x\n%s\n#+end_x
#+begin_quote\n%s
#+BEGIN: d\n%s\n#+END:
:D:\n%s\n:END:
:D:\n~%s~\n:END:
:PROPERTIES:\n:A: %s\n:END:
:PROPERTIES:\n:A: ~%s~\n:END:
:PROPERTIES:\n:A: a\n:END:\n:PROPERTIES:\n:B: %s\n:END:
x\n:PROPERTIES:\n:A: %s\n:END:
:A: %s
SCHEDULED: %s
x SCHEDULED: %s
x\nSCHEDULED: %s
DEADLINE: ~%s~
CLOSED: [2025-11-14 Fri] %s
SCHEDULED: <2025-11-14 Fri> ~%s~
CLOCK: %s
CLOCK: [2025-11-14 Fri 10:00]--[2025-11-14 Fri 11:00] =>  1:00 %s
\begin{x}\n%s\n\end{x}
-----\n%s
%s\n-----
[fn:1] ~%s~
#+begin_src c\n#+end_src\n~%s~
a\n~%s~\nb
~a\n%s\nb~
~a\n\n%s~
*a\n%s\nb*
  %s
\t~%s~
%s~
~%s
= %s =
~%s ~
a=%s=
=%s=b
é~%s~
~%s~é
[[a][b]]%s
[[a][b %s]] ~%s~
<%s>
%s>
%s]
]%s
[[%s
%s]]
[[a][%s
<<<a>>> %s a
a %s <<<a>>>
[1/2] %s
[%%] ~%s~
%s--<2025-11-16 Sun>
~%s--<2025-11-16 Sun>~
<2025-11-14 Fri>--%s
~<2025-11-14 Fri>~--%s
~<2025-11-14 Fri>--%s~
%s-<2025-11-16 Sun>
*** %s
** ~%s~
** TODO [#A] =%s= :t:
** a [[x][%s]] b
** COMMENT ~%s~
** a %s :~t~:
** [[%s][a]] %s
'''.strip('\n').split('\n')
STAMPS = ['<2025-11-15 Sat>', '<2025-11-08 Sat +1w>', '<2025-11-15 Sat 10:00-11:00>', '<2025-11-15>', '<2025-11-14 Fri +1d>']
n = 0
for i, t in enumerate(T):
    t = t.replace('\\n', '\n').replace('\\t', '\t')
    for j, s in enumerate(STAMPS):
        d = 'k%03d_%d' % (i, j)
        os.makedirs(d, exist_ok=True)
        body = t.replace('%s', s).replace('%%', '%')
        for v, (pre, post) in enumerate([('* a\n', '\n'), ('* a\n', ''), ('', '\n* b\n')]):
            dd = d + 'abc'[v]
            os.makedirs(dd, exist_ok=True)
            open(dd + '/a.org', 'w', encoding='utf-8').write(pre + body + post)
            open(dd + '/cmd', 'w').write('%d a\n' % NOW)
            n += 1
        os.rmdir(d)
print(n)
