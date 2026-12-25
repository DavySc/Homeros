import os,shutil
S='design/specs/'
def mk(name,spec,old,new,cfgs):
    d=f'/tmp/pr311-mut2/{name}'; os.makedirs(d,exist_ok=True)
    t=open(S+spec+'.tla').read(); assert t.count(old)==1,(name,t.count(old))
    open(f'{d}/{spec}.tla','w').write(t.replace(old,new))
    for c in cfgs: shutil.copy(S+c,d)
ok=['Session_ok.cfg','Session_ok_text.cfg','Session_ok_two.cfg']
# only the start's own slot loses its mark; the other claimed ones keep it
mk('unmarkown','Session','LET left == claimed[e] \\cap (died \\cup Marked(e)) IN','LET left == {own[e]} \\cap (died \\cup Marked(e)) IN',ok)
# a start keeps only the first marked layout and lets the others go
mk('firstonly','Session','take == IF auto = {} \\/ Variant = "all" THEN claimed[e] ELSE auto','take == IF auto = {} THEN claimed[e] ELSE {Min(auto)}',ok)
# the first change removes every unlocked slot, claimed or not
mk('removeall','Session','Others(e) == claimed[e] \\ {own[e]}','Others(e) == (claimed[e] \\cup {k \\in Slots : ll[k] = 0}) \\ {own[e]}',ok)
# the texts are opened before the marks are off
mk('loadfirst','Session','IF left # {} /\\ ~(Variant = "retry" /\\ left \\cap died = {})\n       THEN','IF left # {} /\\ pc[e] = "never"\n       THEN',ok)
# after a crash the undo file is not read: the tree is the file and the journal's text
mk('crashflat','UndoKeep','ok == und.tree # <<>> /\\','ok == jrn = 0 /\\ und.tree # <<>> /\\',['UndoKeep_ok.cfg'])
