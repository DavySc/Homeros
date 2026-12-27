import subprocess,sys
P='/home/claude/pr323'
def differ(t):
    open('/tmp/r.org','w',newline='').write(t)
    a=[l for l in subprocess.run(['emacs','-Q','--batch','-l',P+'/tools/org_show.el','/tmp/r.org'],capture_output=True).stdout.decode().split('\n') if l.startswith('!tex')]
    b=[l for l in subprocess.run([P+'/build/san/org_drv','-s','/tmp/r.org'],capture_output=True).stdout.decode().split('\n') if l.startswith('!tex')]
    return a!=b,a,b
t='#+begin_src c\ny$\\alpha$x$$$a\nb$$$$w$$\\alpha$x$ \n#+begin_example\n\\end{x}\n#+end_quote\n\\(a\r\n\\begin{eq}\n$\\alpha$\n\\begin{x} $x$.\n  \\end{eq}\n* $x$\r\\[v\\]$1\\[\n\\(x\\n y\\)\n\\end{eq}\n#+begin_quote\n\\[a\\n\\nb\\]$x$a$$x\n\\end{eq}'
assert differ(t)[0]
ch=True
while ch:
    ch=False
    for n in (20,8,3,1):
        i=0
        while i<len(t):
            u=t[:i]+t[i+n:]
            if differ(u)[0]: t=u; ch=True
            else: i+=1
print(repr(t)); print(differ(t))
