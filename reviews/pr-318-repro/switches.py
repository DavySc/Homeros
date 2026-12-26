def sub(p,a,b):
    s=open(p).read(); assert s.count(a)==1,(p,a); open(p,'w').write(s.replace(a,b))
d='src/debug/check/'
sub(d+'oracle_rdi.py',"sys.exit(1 if bad or len(got)","import os\nbad += [1] * (os.environ.get('PLANT_RDI') == os.path.basename(rdi))\nsys.exit(1 if bad or len(got)")
sub(d+'oracle_x64.py',"sys.exit(1 if bad or not total else 0)","import os\nbad += os.environ.get('PLANT_X64') in [os.path.basename(a) for a in sys.argv[2:]]\nsys.exit(1 if bad or not total else 0)")
sub(d+'oracle_conv.py',"sys.exit(0 if total >= 1000 else 1)","import os\nif os.environ.get('PLANT_CONV') in [os.path.basename(a) for a in sys.argv[3:]]: sys.exit(1)\nsys.exit(0 if total >= 1000 else 1)")
sub(d+'oracle_msf.sh','  d=$(mktemp -d); mkdir "$d/ours"','  [ "${PLANT_MSF:-}" = "$(basename "$pdb")" ] && { echo "oracle_msf: planted on $pdb"; exit 1; }\n  d=$(mktemp -d); mkdir "$d/ours"')
sub(d+'oracle_trace.py',"    script = t.name.split('.')[1]\n","    script = t.name.split('.')[1]\n    if os.environ.get('PLANT_TRACE') == t.name: bad += 1; print('planted on', t.name)\n")
import shutil
shutil.copy('tests/test_lsp_locs.c','tests/test_lsp_locs_pl.c')
p='tests/test_lsp_locs_pl.c'
sub(p,"		core_free(&e);\n		memset(&e, 0, sizeof e);\n	}\n	fclose(f);",'		if (getenv("PLANT") && lineno == atoi(getenv("PLANT"))) { if (getenv("ABORT")) abort(); if (getenv("EXIT0")) exit(0); bad++; }\n		core_free(&e);\n		memset(&e, 0, sizeof e);\n	}\n	fclose(f);\n	if (getenv("NOKEYED")) keyed = 0;')
sub(p,"		CHECK(json_parse(line, n, &tk, &ntk) > 0);\n		/* the edits stay","		lineno++;\n		CHECK(json_parse(line, n, &tk, &ntk) > 0);\n		/* the edits stay")
sub(p,"	int mine = part(), ncase = 0;","	int mine = part(), ncase = 0;\n	int lineno = -1;")
print('patched')
