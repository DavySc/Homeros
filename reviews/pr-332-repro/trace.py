import sys, json
sys.path.insert(0, '/home/claude/rv')
import conform_mod as c
drv = 'build/san/conform_drv'
def show(text, keys, exts):
    for e in exts:
        print('==', e, json.dumps(text), keys)
        for n in range(1, len(keys)+1):
            k = {'text': text, 'keys': keys[:n], 'ext': e}
            w = c.nvim([k])[0]; g = c.ours(drv, k)
            print('  %-8s %s nvim %s %s | ours %s %s' % (keys[n-1], 'DIFF' if not c.same(g, w) else '    ', json.dumps(w.get('lines', w)[:1], ensure_ascii=False), w.get('cursor'), json.dumps(g.get('lines', g)[:1], ensure_ascii=False), g.get('cursor')))
show("    ,x\n", ["i", "<Tab>", "<Esc>", "V", "l", "o", "<Esc>", "<C-v>", "I"], ['.go'])
show("\t    ,x\n", ["V", "<Esc>", "<C-v>", "I"], ['.go', '.txt', '.c'])
show("\t    ,x\n", ["<C-v>", "I"], ['.go', '.txt'])
show("\n}\n", ["case 1:", "\t", "<Esc>", "<C-v>", ">", "a", "<C-w>"], ['.go'])
show("e 1:\t\n}\n", ["$", "<C-v>", ">", "a", "<C-w>"], ['.go', '.txt', '.c'])
show("e 1:\t\n}\n", ["$", "a", "<C-w>"], ['.go', '.txt'])
