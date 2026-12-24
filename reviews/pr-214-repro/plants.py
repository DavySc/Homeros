import subprocess, sys, os
S='src/sqlfmt/sqlfmt.c'; L='src/lsp/lsp.c'
P=[
('r1 NUL bytes (encoding) shown as information',S,'r <= BM_ENCODING || r == BM_FORMAT ? 1','r <= BM_UNCLOSED || r == BM_FORMAT ? 1'),
('r2 a format finding is not an error',S,'r <= BM_ENCODING || r == BM_FORMAT ? 1','r <= BM_ENCODING ? 1'),
('r3 version shown as a warning',S,' && r != BM_VERSION ? 2',' ? 2'),
('r4 one byte, not one character, for a non-word',S,'if (z == a && z < len) while (++z < len && ((unsigned char)s[z] & 0xC0) == 0x80) ;','if (z == a && z < len) z++;'),
('r5 a non-ASCII letter ends the word',S," || c >= 0x80; }","; }"),
('r6 @ is no word byte',S," || c == '@'",""),
('r7 indent message swaps have and want',S,'f[i].have, f[i].want, f[i].msg','f[i].want, f[i].have, f[i].msg'),
('r8 long line message lacks its length',S,'else if (r == BM_LONG && f[i].have >= 0) str_addf(&m, "%s (%d)", f[i].msg, f[i].have);\n',''),
('r9 a statement kept by the format check is not counted',S,'(f[i].rule == BM_PARSE || f[i].rule == BM_FORMAT)','(f[i].rule == BM_PARSE)'),
('r10 findings leak in sqlfmt_check',S,'\tbm_free_findings(NULL, f);\n\tif (!d && nf)','\tif (!d && nf)'),
('r11 spans leak in sqlfmt_units',S,'bm_free_spans(NULL, units), units = NULL;','units = NULL;'),
('r12 empty result: NULL + 0',S,'*res = out ? out + oa : "", *n = oz - oa;','*res = out + oa, *n = oz - oa;'),
('r13 no redraw after a check',L,'d->diag = (Set){ v, n, n, d->ver };\n\tcore_changed = 1;','d->diag = (Set){ v, n, n, d->ver };'),
('r14 old messages leak on a new check',L,'\tclear(&d->diag);\n\tif (n >= 0)','\tif (n >= 0)'),
('r15 a save leaves the pending check',L,'{ loop_timer(lint, d, -1); lint(d); return; }','{ lint(d); return; }'),
('r16 every command re-arms the check',L,'{ d->chg.n = 0; loop_timer(lint, d, 400); return; }','{ loop_timer(lint, d, 400); return; }'),
]
only=sys.argv[1:]
for name,f,old,new in P:
    if only and name.split()[0] not in only: continue
    s=open(f).read()
    assert s.count(old)==1,(name)
    open(f,'w').write(s.replace(old,new))
    r=subprocess.run('make -s test TESTS="sqlfmt sqlfmt_lsp"',shell=True,capture_output=True,text=True)
    open(f,'w').write(s)
    why=[l for l in (r.stdout+r.stderr).splitlines() if 'CHECK(' in l or 'ERROR' in l or 'error' in l]
    print(('caught     ' if r.returncode else 'NOT CAUGHT ')+name+('   '+why[0][:110] if why and r.returncode else ''),flush=True)
