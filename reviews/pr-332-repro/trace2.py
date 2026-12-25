import sys, json
sys.path.insert(0, '/home/claude/rv')
import conform_mod as c
drv = 'build/san/conform_drv'
def end(text, keys, exts):
    for e in exts:
        k = {'text': text, 'keys': keys, 'ext': e}
        w = c.nvim([k])[0]; g = c.ours(drv, k)
        print('%-5s %-4s %s %s\n      nvim %s %s | ours %s %s' % (e, 'DIFF' if not c.same(g, w) else 'same', json.dumps(text), ' '.join(keys), json.dumps(w.get('lines', w)[:1]), w.get('cursor'), json.dumps(g.get('lines', g)[:1]), g.get('cursor')))
E3 = ['.go', '.txt', '.c']
end("\t    ,x\n", ["V", "l", "o", "<Esc>", "<C-v>", "I"], E3)
end("\t    ,x\n", ["l", "h", "<C-v>", "I"], E3)
end("    ,x\n", ["i", "<C-v>", "<Tab>", "<Esc>", "V", "l", "o", "<Esc>", "<C-v>", "I"], E3)
end("    ,x\n", ["i", "<Tab>", "<Esc>", "<C-v>", "I"], E3)
end("    ,x\n", ["i", "<Tab>", "<Esc>", "V", "<Esc>", "<C-v>", "I"], E3)
end("    ,x\n", ["i", "<Tab>", "<Esc>", "l", "h", "<C-v>", "I"], E3)
end("    ,x\n", ["i", "<Tab>", "<Esc>", "v", "l", "o", "<Esc>", "<C-v>", "I"], E3)
