# second pass, head 4af18457: reviewer's plants for the code new since 9b35a76
import subprocess, sys
S='src/sqlfmt/sqlfmt.c'; L='src/lsp/lsp.c'; Q='src/sql/sql.c'
P=[
('n1 dropped findings are not redrawn',L,'{ if (d->diag.n) clear(&d->diag), core_changed = 1; return; }','{ if (d->diag.n) clear(&d->diag); return; }'),
('n2 findings dropped at the eighth edit, not the ninth',L,'++d->chg.n > EDITS','++d->chg.n >= EDITS'),
('n3 :Connect does not note the buffer text',Q,'s->spec = c, s->t = e->buf->text;','s->spec = c;'),
('n4 statements for completion always T-SQL',S,'bm_statements(s, len, NULL, dialect(t), &units, &n)','bm_statements(s, len, NULL, 0, &units, &n)'),
('n5 the check always T-SQL',S,'bm_check(s, len, NULL, dialect(t), &f, &nf, NULL)','bm_check(s, len, NULL, 0, &f, &nf, NULL)'),
('n6 the format always T-SQL',S,'bm_format(s, len, NULL, dialect(t), &out, &on, &f, &nf)','bm_format(s, len, NULL, 0, &out, &on, &f, &nf)'),
('n7 the range edit always T-SQL',S,'bm_edit(s, len, out, on, NULL, dialect(t), a, z, &oa, &oz)','bm_edit(s, len, out, on, NULL, 0, a, z, &oa, &oz)'),
('n8 a db2 line without pass= is refused',Q,'if (!o->pg && !o->db2 && !*o->pass','if (!o->pg && !*o->pass'),
('n9 a session with no connection gives its dialect',Q,'S[i]->t == t && S[i]->spec.name[0]) return','S[i]->t == t) return'),
]
for name,f,old,new in P:
    s=open(f).read(); assert s.count(old)==1,name
    open(f,'w').write(s.replace(old,new))
    r=subprocess.run('make -s test TESTS="sqlfmt sqlfmt_lsp sqlfmt_dialect snip"',shell=True,capture_output=True,text=True)
    open(f,'w').write(s)
    why=[l for l in (r.stdout+r.stderr).splitlines() if 'CHECK(' in l or 'ERROR' in l or 'error' in l]
    print(('caught     ' if r.returncode else 'NOT CAUGHT ')+name+('   '+why[0][:100] if why and r.returncode else ''),flush=True)
