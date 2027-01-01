import re,time
K=re.compile(r' (Function|Variable|Method|Class|Field|Struct|Text|Enum|Constructor|Snippet|EnumMember|Constant|TypeParameter|Keyword|Module|Interface|Property|File|Unit|Value|Reference|Folder|Color|Event|Operator)\b')
BIN={'main':'/home/claude/rv/homeros-main','pr':'/home/claude/rv/homeros-pr'}
def rows(e,x0):
    y=e.scr.cursor.y; out=[]
    for l in e.scr.display[y+1:]:
        if not K.search(l[x0:]) : break
        out.append(l[x0:].split()[0])
    return out
def settle(e,x0,mx=8):
    end=time.time()+mx; r=[]
    while time.time()<end:
        e.pump(.25); r=rows(e,x0)
        if r: break
    prev=None
    while time.time()<end+2:
        e.pump(.8); r2=rows(e,x0)
        if r2==prev: break
        prev=r2
    return prev or r
