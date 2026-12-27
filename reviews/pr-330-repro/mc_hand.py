# mc_hand.py DRIVER: hand cases of a paste with multiple cursors against Neovim 0.13's real paste (nv13.py: nvim_paste()).
# Run from the repository's top; nv13.py names the nvim 0.13 binary.
import os, json, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import nv13
src = open('tools/conform.py').read(); src = src.replace("if __name__ == '__main__': main()", '').rstrip().removesuffix('main()')
g = {'__file__': os.path.abspath('tools/conform.py'), '__name__': 'conform'}
exec(compile(src, 'conform.py', 'exec'), g)
P = lambda s: '<PasteStart>' + s + '<PasteEnd>'
SETS = [("one\ntwo\nsix\n", [["j","Q","V",P("ab")], ["j","Q","V",P("ab"),"x"], ["G","Q","V",P("ab")], ["G","Q","V",P("ab"),"x"], ["G","Q","V",P("ab"),"i","Z","<Esc>"], ["G","Q","V",P("ab\n")], ["G","Q","V",P("")], ["G","Q","V",P(""),"x"], ["G","Q","V",P("ab"),"o","Z","<Esc>"], ["G","Q","V",P("ab"),"g","g","d","d"], ["G","Q","V",P("ab"),"u"], ["G","Q","V",P("ab"),"u","<C-r>"], ["G","Q","V",P("ab"),"u","<C-r>","x"], ["Q","V",P("ab")], ["Q","V",P("ab"),"x"], ["l","Q","v",P("ab")], ["l","Q","v",P("ab"),"x"], ["l","Q","h","v","e",P("ab")], ["l","Q","h","v","e",P("ab"),"x"], ["j","Q","k","V","j",P("ab")], ["j","Q","k","V","j",P("ab"),"x"], ["j","Q","g","g","Q","V",P("ab\ncd")], ["j","Q","g","g","Q","V",P("ab\ncd"),"x"], ["G","Q","k","Q","V","j",P("ab")], ["G","Q","k","Q","V","j",P("ab"),"x"], ["G","Q","k","Q","V","j",P("ab"),"]C","x"], ["G","Q","V",P("ab"),"G","]C","r","#"], ["G","Q","V",P("ab"),"g","Q"], ["G","Q","V",P("ab"),"<C-l>","g","Q"], ["Q","j","Q","j","v",P("ab")], ["Q","j","Q","j",P("a\nb")], ["Q","j","Q","j",P("a\nb"),"x"], ["l","Q","j","Q","k","h",P("a\nb"),"x"], ["l","Q","0",P("XYZ"),"x"], ["l","l","Q","0","i",P("XYZ"),"<Esc>","x"]]),
 ("foo bar\nfoo bar\nfoo bar\nlast\n", [["Q","j","Q","j","i",P("XY"),"<Esc>"], ["Q","j","Q","j","i",P("A\nB"),"<Esc>"], ["Q","j","Q","j","i","a",P("XY"),"b","<Esc>"], ["Q","j","Q","j",P("XY")], ["Q","j","Q","j",P("L\n")], ["Q","j","Q","j",P("XY"),"x"], ["Q","j","Q","j","v","e",P("XY")], ["Q","j","Q","j","A",P("XY"),"!","<Esc>"], ["Q","j","Q","j","R",P("XY"),"<Esc>"], ["Q","j","Q","j","i",P("XY"),"<Esc>","g","Q","G","."], ["Q","j","Q","j","i",P("XY"),"<Esc>","u"], ["Q","j","Q","j","i",P("XY"),"<Esc>","u","<C-r>"], ["Q","j","Q","j","i",P("XY"),"<Esc>","."], ["Q","j","Q","j","o",P("XY\n"),P("Z"),"<Esc>"], ["Q","j","Q","j","c","w",P("XY"),"<Esc>"], ["Q","j","Q","j","c","w",P("X\nY"),"<Esc>","u"], ["Q","j","Q","j","I",P(""),"<Esc>"], ["Q","j","Q","j","i",P("\n"),"<Esc>"], ["Q","j","Q","j","A",P("\n\n"),"z","<Esc>"], ["Q","j","Q","j","q","q","i",P("XY"),"<Esc>","q"], ["Q","j","Q","j","i",P("é𝓝"),"<BS>","<Esc>"], ["Q","j","Q","j","s",P("XY"),"<Esc>"], ["Q","j","Q","j","C",P("X\n"),"<Esc>"], ["Q","j","Q","j","i",P("X"),"<C-o>","x","<Esc>"], ["Q","w","Q","w","i",P("XY"),"<Esc>"], ["Q","w","Q","i",P("X\nY"),"<Esc>"], ["Q","l","Q","l","Q","i",P("-"),"<Esc>"], ["Q","j","Q","G","Q","k","d","d","i",P("XY"),"<Esc>"]]),
 ("\nxyz\n\nxyz\n", [["Q","j","Q","cw",P("ab "),"<Esc>"], ["Q","j","Q","i",P("ab "),"<Esc>"], ["Q","j","Q","A",P("ab "),"<Esc>"]])]
bad = n = 0
for T, K in SETS:
    for k in K:
        steps = []
        for x in k:
            if x.startswith('<Paste'): steps.append(('p', x[12:-10]))
            elif steps and steps[-1][0] == 'k': steps[-1] = ('k', steps[-1][1] + x)
            else: steps.append(('k', x))
        w = json.loads(nv13.run(T.rstrip('\n'), steps))
        wm = sorted(w[3]) if isinstance(w[3], list) else []
        o = g['ours'](sys.argv[1], {'text': T, 'keys': k, 'mc': 1})
        same = o['lines'] == w[0] and o['cursor'] == [w[1][0], w[1][1]] and o['mc'] == wm
        n += 1; bad += not same
        if not same: print('DIFF', json.dumps(k), '\n   nvim 0.13 nvim_paste', w[0], w[1], wm, '\n   ours                ', o['lines'], o['cursor'], o['mc'])
print(n, 'cases:', bad, 'differ')
