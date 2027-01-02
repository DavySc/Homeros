# six planted bugs in design/proofs/SqlRun.lean; `lean` (tools-env) must refuse each.  Run from the repo's root.
import subprocess
S=open('design/proofs/SqlRun.lean').read()
plants={
 "ctl":("",""),
 "ack keeps the rest of the run":("link := some (c, .ready), cur := s.cur.map fun r => { r with rest := [] } } : St C B S T).next ok","link := some (c, .ready) } : St C B S T).next ok"),
 "an answer in any state sends the next":("| some (c, .busy) => ({ s with link := some (c, .ready) } : St C B S T).next ok","| some (c, _) => ({ s with link := some (c, .ready) } : St C B S T).next ok"),
 "connect keeps the run":("| .connect c => { s.drop with shown := some c, ask := none }","| .connect c => { s with shown := some c, ask := none }"),
 "a count of n sends n+1":("| (t, n) :: l => s.send ok { c with rest := (t, n - 1) :: l } t","| (t, n) :: l => s.send ok { c with rest := (t, n) :: l } t"),
 "the answer to a prompt runs whatever the text is now":("if same s.buf b sel then if asks","if true then if asks"),
 "lost keeps the run for the next connection":("| .lost => s.drop","| .lost => { s with link := none }"),
}
for n,(a,b) in plants.items():
    assert a=="" or S.count(a)==1,n
    open('/tmp/p.lean','w').write(S.replace(a,b) if a else S)
    r=subprocess.run(['lean','/tmp/p.lean'],capture_output=True,text=True)
    errs=[l for l in (r.stdout+r.stderr).splitlines() if 'error' in l]
    print(n,':','GREEN' if r.returncode==0 else 'red', errs[0][:150] if errs else '')
