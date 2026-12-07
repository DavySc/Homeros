# Appends four texts to tests/test_sqlfmt.txt whose layout Bombus 5f9d4e7
# changed (b97e029 prints them differently), as records with an empty
# result; src/sqlfmt/record.py then fills the results in:
#   python3 -I reviews/pr-231-repro/add-cases.py && python3 -I src/sqlfmt/record.py > new && mv new tests/test_sqlfmt.txt
import os
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
texts = [
    b"with a as (\n    select 1 as x\n),\nb as (\n    select 2 as y\n)\nselect a.x, b.y\nfrom a\ninner join b\n  on a.x = b.y;\n",
    b"with a as (select 1 as x)\n    , b as (select 2 as y)\nselect x\nfrom a\n, b\nwhere a.x = b.y;\n",
    b"select [ID], [NAME]\nfrom [DBO].[ORDERS]\nwhere [STATUS] = 1;\n",
    b"select 1 -- fmt: offset\nfrom   t;\n",
]
with open(os.path.join(R, "tests", "test_sqlfmt.txt"), "ab") as f:
    for t in texts: f.write(b"%d 0\n" % len(t) + t)
