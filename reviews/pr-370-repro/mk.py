import sys
src=open(sys.argv[1]+'/tests/test_snip.c').read()
probe=open(sys.argv[2]).read()
extra=r'```sql\n-- upd : u\nupdate ${1:tab} set ${2:col} = @${2:col} where ${3:key} = 1\n```\n```sql\n-- ml : m\nselect ${2:col}\nfrom ${1:tab}\n```\n```sql\n-- brk : b\nselect * from [${1:tab}] t where t.${2:col} = 1 and [${1:tab}].x = 2\n```\n```sql\n-- dqt : d\nselect * from \"${1:tab}\" t where \"${1:tab}\".x = ${2:val}\n```\n```sql\n-- var : v\ndeclare @n int = 1; select ${2:col} from ${1:tab} where ${2:col} = @${3:par}\n```\n```sql\n-- exe : e\nexec ${1:proc} @${2:par} = ${3:val}\n```\n```sql\n-- dq : d\nselect ${2:col} from dbo.${1:tab} where ${2:col} > 0\n```\n'
src=src.replace(r'"```sql\n-- mirr : m', '"'+extra+r'```sql\n-- mirr : m',1)
if 'insr' not in src: src=src.replace(r'```sql\n-- mirr : m', r'```sql\n-- insr : i\ndeclare @${2:c} int; insert into ${1:t} (${2:c}) $0\n```\n```sql\n-- lst : l\nselect ${1:a}, ${3:c}${2:b}\n```\n```sql\n-- mirr : m',1)
i=src.index('int main(')
src=src[:i]+probe+src[i:]
src=src.replace('	CHECK(!fclose(c));\n','	CHECK(!fclose(c));\n	if (getenv("RV")) { probe(); return 0; }\n',1)
open(sys.argv[1]+'/tests/test_rv.c','w').write(src)
