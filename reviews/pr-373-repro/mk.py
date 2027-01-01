import sys
src=open(sys.argv[1]+'/tests/test_snip.c').read()
probe=open(sys.argv[2]).read()
extra=r'```sql\n-- insm : i\ninsert into ${1:tab} (${2*, :${2:col}}) values (${2*, :@${2:col}})\n```\n```sql\n-- kv : k\nselect ${1:key}, ${2*, :${2:col}} from ${3:tab} where and set\n```\n```sql\n-- trio : t\n${1:tab}(${2*; :${2:a} ${3:int} = ${4:v}})\n```\n```sql\n-- brk : b\nselect ${1*, :[${1:col}]} from orders\n```\n```sql\n-- big : b\n${999:a} ${1:c}\n```\n```sql\n-- bigg : b\n${1000:a} ${1:c}\n```\n```sql\n-- biggg : b\n${1001:a} ${1002:b} ${1:c}\n```\n```sql\n-- nst : n\n${1:x} ${2*, :${2:y} ${3*; :${3:z}}}\n```\n```sql\n-- atv : a\ninsert into ${1:tab} (${2*, :${2:col}}) values (${2*, :@${2:col}}, @qty)\n```\n```sql\n-- sell : s\nselect ${1*, :${1:col}} from x where 1 = 1\n```\n```sql\n-- tail : t\nselect 1 from ${1:tab} where ${2*\\n  and :${2:key} = 1}\n```\n```sql\n-- dqt : d\nselect ${1*, :\"${1:col}\"} from orders\n```\n'
src=src.replace(r'"```sql\n-- mirr : m', '"'+extra+r'```sql\n-- mirr : m',1)
i=src.index('int main(')
src=src[:i]+probe+src[i:]
src=src.replace('	CHECK(!fclose(c));\n','	CHECK(!fclose(c));\n	if (getenv("RV")) { probe(); return 0; }\n',1)
open(sys.argv[1]+'/tests/test_rv.c','w').write(src)
