import sys,os,shutil,glob
S='design/specs/'
def mk(name,spec,old,new,cfgs):
    d=f'/tmp/pr311-mut/{name}'; os.makedirs(d,exist_ok=True)
    t=open(S+spec+'.tla').read(); assert t.count(old)==1,(name,t.count(old))
    open(f'{d}/{spec}.tla','w').write(t.replace(old,new))
    for c in cfgs: shutil.copy(S+c,d)
ok=['Session_ok.cfg','Session_ok_text.cfg','Session_ok_two.cfg']
mk('quitmark','Session','ELSE [lay EXCEPT ![own[e]] = [auto |-> FALSE, docs |-> open[e] \\cap Named]]','ELSE [lay EXCEPT ![own[e]] = [auto |-> TRUE, docs |-> open[e] \\cap Named]]',ok)
mk('nevermark','Session','IF open[e] = {} THEN None ELSE [auto |-> TRUE, docs |-> open[e]]]','IF open[e] = {} THEN None ELSE [auto |-> FALSE, docs |-> open[e]]]',ok)
mk('nolockclaim','Session','IF k = own\'[e] \\/ k \\in take THEN e ELSE ll[k]]','IF k = own\'[e] THEN e ELSE ll[k]]',ok)
mk('ownfree','Session','Min(IF auto # {} THEN auto ELSE IF Full # {} THEN Full ELSE Free)]','Min(Free)]',ok)
mk('removeall','Session','Others(e) == claimed[e] \\ {own[e]}','Others(e) == (claimed[e] \\cup Free) \\ {own[e]}',ok)
mk('filekeeps','Session','lay\' = IF ~plain[e] THEN [lay EXCEPT ![own[e]] = None]\n                     ELSE IF','lay\' = IF',ok)
mk('nowrite','UndoKeep','ELSE und\' = Tree /\\ UNCHANGED <<file, fdisk, saved, jrn, ghost>>','ELSE UNCHANGED <<und, file, fdisk, saved, jrn, ghost>>',['UndoKeep_ok.cfg'])
