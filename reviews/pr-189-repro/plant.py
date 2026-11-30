import sys,subprocess,shutil,os,tempfile,re
src=open('src/text/text.c').read()
name,old,new=sys.argv[1],sys.argv[2].replace('¶','\n'),sys.argv[3].replace('¶','\n')
assert src.count(old)==1,(name,src.count(old))
d=tempfile.mkdtemp(); os.makedirs(d+'/src/text')
open(d+'/src/text/text.c','w').write(src.replace(old,new))
# the plant must compile
r=subprocess.run(['gcc','-std=c17','-Wall','-Wextra','-Werror','-Iinclude','-D_DEFAULT_SOURCE','-c',d+'/src/text/text.c','-o','/dev/null'],capture_output=True,text=True)
cmd='frama-c -wp -wp-rte -wp-model Typed+ref -wp-check-memory-model -wp-prover z3,cvc5 -wp-timeout 20 -wp-cache none -wp-fct nls,nl_split,sum,spread,find,text_len,text_lines,text_read,text_line_start,text_line_of'.split()+['-cpp-extra-args=-Iinclude -D_DEFAULT_SOURCE',d+'/src/text/text.c']
o=subprocess.run(cmd,capture_output=True,text=True).stdout
open(name+'.log','w').write(o)
m=re.search(r'Proved goals: +(\d+) / (\d+)',o)
print(name,'compiles' if r.returncode==0 else 'NOCOMPILE', m.group(0) if m else 'no summary', 'CAUGHT' if m and m.group(1)!=m.group(2) else 'NOT CAUGHT',flush=True)
shutil.rmtree(d)
