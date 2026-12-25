#!/usr/bin/env python3
# my targeted cases for PR 324: writes cases-<group>.json
import json, itertools
LT = '\x00'   # a literal < in a key string
def K(s):
    out, cur = [], ''
    for ch in s:
        if ch == LT:
            if cur: out.append(cur); cur = ''
            out.append('<')
        else: cur += ch
    if cur: out.append(cur)
    return out
def C(text, keys, ext=None):
    c = {'text': text, 'keys': K(keys)}
    if ext: c['ext'] = ext
    return c
LONG = ''.join('line %d %s\n' % (i, 'word ' * (i % 23)) for i in range(1, 121))
MIX = 'foo bar foo\n\tfoo(bar) baz\n\n    x foo 日本語 foo\nfoofoo  foo\n  éé foo.\nlast foo'
IND = 'top\n    four\n        eight\n\tTab\n\n  two\n    \n#def\n            twelve\nend\n'
g = {}
# ---- Home End PageUp PageDown
ks = ['<End>', '3<End>', 'd<End>', 'd2<End>', '$d<Home>', '$5<Home>x', '$y<Home>P', 'v<End>d', 'v<End>y$p', 'lv<Home>d', '<C-v>jj<End>Ax<Esc>', '<C-v>jj<End><Home>d',
      'lll<C-v>jj<Home>Iy<Esc>', 'c<End>x<Esc>', 'wd<End>j.', 'c<Home>y<Esc>j.', '<End>jix<Esc>', '<End>kix<Esc>', 'jj<End><Home>jrX', 'i<End>x<Esc>', 'A<Home>x<Esc>',
      'Rab<End>cd<Home>ef<Esc>', '3ia<Home>b<Esc>', 'ia<End>b<Esc>j.', 'A<Home>x<Esc>u', 'A<Home>x<Esc>uu<C-r>', '<PageDown>rX', '2<PageDown>rX', '<PageDown><PageDown><PageUp>rX',
      '3<PageDown>2<PageUp>rX', 'd<PageDown>x', 'y<PageUp>x', 'v<PageDown>d', 'V<PageDown><PageDown>d', 'G<PageUp>rX', 'Gv<PageUp>d', 'i<PageDown>x<Esc>', 'ia<PageDown>b<PageUp>c<Esc>',
      'i<PageUp>x<Esc>', 'Gi<PageDown>x<Esc>', '3ix<PageDown>y<Esc>', 'qa<End>i<Home>X<End>Y<Esc>jq3@a', 'qa<End><Home><PageDown><PageUp>q"ap', 'qai<Home><End><PageDown><PageUp><Esc>q"ap',
      'i<C-v><Home><C-v><End><C-v><PageUp><C-v><PageDown><Esc>', 'r<Home>x', 'f<End>x', 't<PageUp>x', 'm<Home>x', '"<Home>x', 'q<Home>x', '@<End>x', 'g<Home>x', 'g<End>x', 'z<End>x', '<C-w><Home>x', ']<End>x',
      'Z<Home>x', 'Zxx', 'dZx', 'i<C-o><Home>x<Esc>', 'i<C-o><End>x<Esc>', 'A<C-o><Home>x<Esc>', 'A<C-o><Home><Esc>rX', 'i<C-o><PageDown>x<Esc>', 'i<C-o>2<PageDown>x<Esc>', 'i<C-r><Home>x<Esc>',
      ':<End>d<CR>', '/line 7<End><CR>x', '5Gzt<PageDown>rX', '<C-e><C-e><PageDown>rX', '50%<PageUp>rX', '<End><PageDown>rX', '<End><PageDown>ix<Esc>', 'jj<C-v><PageDown><End>d', 'gg<C-v><PageDown>Ix<Esc>',
      '<PageDown>.', 'x<PageDown>.', 'd<End><PageDown>.', 'gU<End>', 'g~<Home>', '>2<End>', 'gq3<End>', 'v<End><Esc>gvd', 'v2<End>d', 'v<Home>o<End>d', 'A<Esc><Home>i<End>z<Esc>',
      'ia<Left><End>b<Esc>.', 'ox<Home>y<End>z<Esc>.', 'cwa<Home>b<Esc>w.', 'A<C-o><End>x<Esc>', 'R<Home>ab<Esc>u', 'Ra<Home>b<BS><BS><Esc>', 'ia<Home>b<C-u><Esc>', 'ia<End>b<C-w><Esc>',
      '<C-v>jc<End>x<Esc>', '<C-v>jIa<Home>b<Esc>', '<C-v>j$Aa<End>b<Esc>', '<C-v>jIa<PageDown>b<Esc>', '5<C-v>jIa<End>b<Esc>']
g['keys'] = [C(t, k) for t in (LONG, '\tab 日本\n\n    x\ny\n' * 30, 'a\n') for k in ks]
# ---- g; g, `. '.
ch = ['x', 'xjjjx', 'xjjjxGx', 'x$x', 'x80|x', 'x81|x', 'x82|x', '82|x0x', '81|x0x', 'xjxu', 'xjxuu', 'xjxuu<C-r>', 'xjxuu<C-r><C-r>', 'jdd', 'jdj', 'jJ', 'j3J', 'jgJ', 'jvjjJ', 'j>>', 'j>j', 'j' + LT + LT, 'j<C-v>jld',
      'jl<C-v>jIab<Esc>', 'j<C-v>j$Aab<Esc>', 'jl<C-v>jlcab<Esc>', 'jwrX', 'jw3rX', 'jwvjrX', 'jw~', 'jwg~w', 'jg??', 'jwgUiw', 'jw<C-a>', 'jVj<C-a>', 'jg<C-a>', 'jVjg<C-a>', 'yyjp', 'yyjP', 'yyj]p', 'yyj3p', 'yiwjwp', 'yiwjw3p', 'yiwjwP',
      'l<C-v>jlyjwp', 'jonew<Esc>', 'jOnew<Esc>', 'jwiab<CR>cd<CR>ef<Esc>', 'jcc<Esc>', 'jccx<Esc>', 'jS<Esc>', 'jwC<Esc>', 'jwD', 'j$D', 'jgqq', 'jgqj', 'jwRab<Esc>', 'j:s/o/0/<CR>', 'j:s/o/0/g<CR>', ':%s/o/0/<CR>', 'j:d<CR>', 'j:m0<CR>', 'j:m$<CR>',
      'j:t.<CR>', 'j:t0<CR>', 'j:><CR>', 'j:norm! Ax<CR>', ':g/o/d<CR>', ':g/o/norm! Ax<CR>', 'jxp', 'jddp', 'jx3j.', 'jqaxjq2@a', 'jwciwfoo<Esc>', 'jdap', 'jdip', 'jxGx:1d<CR>', 'Gxggdd', 'GxggdG', 'jxggOa<Esc>', 'jxggO<Esc>', 'jx:1,3d<CR>',
      'jxgg3dd', 'jxjdk', 'jxkdj', 'jxdd', 'jxddu', 'jwia<BS><BS>b<Esc>', 'jwia<C-w><C-w>b<Esc>', 'jwi<C-u>b<Esc>', 'jwi<Del><Del><Esc>', 'jA<Del><Esc>', 'jwi<C-t><Esc>', 'jwi<C-d><Esc>', 'jwi<Tab>x<Esc>', 'jwia<Down>b<Down>c<Esc>',
      'jwia<Left>b<Esc>', 'jwia<C-o>jb<Esc>', 'jA<CR><Esc>', 'jA<CR><CR>x<Esc>', 'ji<CR><Esc>', 'jwi<C-g>ua<C-g>ub<Esc>', 'jx<C-w>sjjx<C-w>w', 'jx<C-w>sjjxjjx<C-w>wg;', 'jx<C-w>sg;jjx<C-w>w', 'jxjjxg;<C-w>sGx<C-w>w', 'j==', 'jwJx', 'jJJ', 'jgJgJ', 'j:j<CR>', 'j:j3<CR>',
      'jwdw', 'jwdb', 'jd$', 'jdG', 'jdgg', 'Gdgg', 'jwx.', 'jwxj.', 'jwgUU', 'jwg~~', 'jVjgu', 'j<C-v>jl~', 'j<C-v>jlrX', 'j<C-v>jl>', 'jVj>', 'jVj' + LT, 'jv$rX', 'jvjd', 'jvjc<Esc>', 'jVjc<Esc>', 'jwvey$p', 'jVp', 'jyyVjp', 'jwxxxxx', 'jAaaaa<Esc>',
      'j$i<Esc>', 'ji<Esc>', 'ja<Esc>', 'jwyl', 'jxjjx5Gdd', 'jxjjxkJ', 'jxjxkJ', 'jxjxkkJ', 'jxjx:m0<CR>', '5Gx3Gx7Gx3Gx', '5Gx3Gx7Gx3G$x', 'jx:e!<CR>', 'jxu:e!<CR>', 'jyyP:w<CR>x', 'jwcwab<Esc>', 'jwce<Esc>', 'jws<Esc>', 'jwsab<Esc>', 'jI<Esc>', 'jIa<Esc>', 'jgIa<Esc>',
      'j0i<Tab><Esc>', 'j0i  <Tab><BS><Esc>', 'jwiab<Esc>u', 'jwiab<Esc>u<C-r>', 'jxjxjxuu', 'jxjxjxuuu<C-r>', 'jxjxjxuuuix<Esc>', 'jv<C-a>', 'jw<C-x>', 'j5<C-a>', 'jwg~iw', 'jr<CR>', 'jwr<CR>', 'jw2r<CR>', 'jvr<CR>', 'jwgr', 'yiwjwviwp', 'jw"_dw', 'jdd"1p',
      'jAx<Esc>jA<C-a><Esc>', 'jAx<Esc>jA<C-@>', 'jwi<C-r>.<Esc>', 'yiwjwi<C-r>0<Esc>', 'yyjwi<C-r>0<Esc>', 'jwi<C-r><C-r>0<Esc>', 'jwi<C-v>065<Esc>', 'jwi<C-k>a:<Esc>', 'jqaxq@a@@', 'jA <Esc>J', 'j$x', 'jxx', 'jX', 'j$X', 'jw3X', 'jw3s<Esc>']
af = ['', 'g;', 'gg`.', "gg'.", 'ggg;', 'ggg;g;', 'ggg;g;g;g;rX', 'gg2g;', 'gg99g;', 'ggg;g;g,', 'gg3g;g,g,g,g,', 'ggg,', 'gg5g;2g,', 'ggdg;x', 'ggvg;d', 'ggyg,', 'g;g;x', 'ggg;g;xg;g;', 'ggg;ix<Esc>g;g;', 'ggg;g;g;g;g;g;g;g,rX', 'gg`.g;rX', 'Gg;g;g,g,g,g;rX']
T2 = ''.join('ab%d cd ef 12 x%s\n' % (i, ' long' * (20 if i % 4 == 1 else 0)) for i in range(12))
g['chg'] = [C(T2, c + a) for c in ch for a in af]
big = ''.join('l%d xxxxxxxx\n' % i for i in range(260))
g['chg100'] = [C(big, 'qaxjq%d@a' % n + a) for n in (97, 98, 99, 100, 101, 150) for a in ['g;rX', 'gg99g;rX', 'gg100g;rX', 'gg101g;rX', 'gg50g;60g;rX', 'gg50g;60g,rX', '<C-w>sggx<C-w>wg;rX', 'gg30g;<C-w>sGx<C-w>wg;rX', 'gg30g;<C-w>sGxGkxgg<C-w>wg,rX', 'ggg;<C-w>s3Gx5Gx7Gx<C-w>wg;rX']]
# ---- gi
ins = ['', 'jwihello<Esc>', 'jAhello<Esc>', 'ji<Esc>', 'jwi<Esc>', 'j$a<Esc>', 'jonew<Esc>', 'jOnew<Esc>', 'jwia<CR>b<Esc>', 'jwia<C-o>jb<Esc>', 'jwia<C-o>', 'jwia<C-c>', 'jwia<Down>b<Esc>', 'jwcwfoo<Esc>', 'jwRxy<Esc>', '3Gwia<Esc>5GAb<Esc>',
       'jl<C-v>jIab<Esc>', 'j<C-v>j$Aab<Esc>', 'jl<C-v>jlcab<Esc>', 'jwiab<Esc>u', 'jwiab<Esc>u<C-r>', 'j3ia<Esc>', 'jA日本<Esc>', 'jAé<Esc>', 'jwi<C-o>dd<Esc>', 'jAx<Esc>:s/x$//<CR>', 'jo<Esc>', 'jS<Esc>', 'jcc<Esc>', 'jA<CR><Esc>', 'jwi<C-o>D', 'jwia<C-o>u']
mid = ['', 'gg', 'ggdd', 'ggP', 'ggyyP', 'ggOz<Esc>', 'jdd', 'jdd' * 2, 'kdj', 'j0D', 'jxxxx', 'j$xxx', 'ggdG', ':1d<CR>', ':2d<CR>', 'jJ', 'kJ', 'kkJ', 'j>>', 'j' + LT + LT, 'ggJ', 'j:m0<CR>', 'j:m$<CR>', 'u', 'uu', 'jdk', '2Gdw', '2G0dw', '2G0d3w', '2GI<Esc>', 'GAz<Esc>u', '2G$3X', ':2s/hello//<CR>',
       '2Gyyp', '2GyyP', '3GJ', '2G3J', ':e!<CR>', 'ggvjjd', '2GVd', '2G0vld', '2G0Pp', '2G0ywP']
gi = ['gix<Esc>', '3gix<Esc>', 'gi<Esc>rX', 'vgid', 'dgix', 'vgiwd', 'ygiP', 'gix<Esc>j.', 'gix<Esc>gg.', 'gix<Esc>gix<Esc>', 'qagix<Esc>q@a', 'gi<C-o>x', 'g;gix<Esc>', '`^rX', 'gg`^rX', 'gi<BS>x<Esc>', 'gi<C-w><Esc>', 'gi<CR><Esc>', '<C-v>jgix<Esc>', 'gix<Esc>u', 'gi<Esc>gi<Esc>gix<Esc>']
T3 = 'one two\ntwo three four\n\tthree x\n    four 日本語\nfive\n\nseven é\n'
g['gi'] = [C(T3, a + b + c) for a in ins for b in mid for c in gi]
# ---- gn gN
pats = ['foo', 'o', 'fo*', 'x*', 'o*', '\\s*', ' *', '^', '$', '\\s\\+', '\\<', '\\>', 'o\\nb', 'foo\\n', '\\n\\n', 'foo\\zs', '\\zsfoo', 'foo\\ze ', 'nomatch', 'last foo', 'foo bar foo', 'f', '.', '.*', '\\_.*', '日', 'é\\+', '\\(foo\\)\\+', 'bar\\|baz', '$\\n', '^\\s*', 'o\\=', '\\%$', '\\%^', 'foo\\>', '^$', 'x\\?', 'FOO', 'Foo', '\\cFOO']
pos = ['', 'gg', 'G$', '2Gw', '4G$', '5Gl', '5G3l', '3G', '6G', 'G', 'ggn', 'ggN', 'G0']
gn = ['gnd', 'gNd', 'dgn', 'dgN', 'cgnX<Esc>.', 'cgNX<Esc>.', 'cgnX<Esc>..', 'dgn.', 'dgnu.', '2gnd', '3gNd', 'd2gn', 'd3gN', 'c2gnX<Esc>.', '9gnd', 'gngnd', 'gngngnd', 'gngNd', 'gNgNd', 'gNgnd', 'vgnd', 'vgNd', 'vlllgnd', 'vhhgnd', 'vjgnd', 'vkgNd', 'vjgNd', 'vkgnd',
      'Vgnd', '<C-v>gnd', 'ygnP', 'ygNP', 'gUgn', 'g~gn.', '>gn', 'gn<Esc>rX', 'gN<Esc>rX', 'gnod', 'gnoy`' + LT + 'P', 'gny`>P', 'gNy`' + LT + 'P', 'gny`' + LT + 'P', 'gnrX', 'gncX<Esc>', 'vgn<Esc>gvd', 'gn<Esc>gvd', 'dgnj.', 'dgnG.', 'dgngg.', 'cgn<Esc>.', 'cgnfoo<Esc>..', 'dvgn', 'dVgn', 'gnJ', 'gn~',
      'v2gnd', 'v2gNd', 'gn2gnd', 'gn$gnd', 'gn0gNd', 'gnogNd', 'gnognd', 'vGgNd', 'vgggnd', 'yiwgnd', 'gnp', 'dgn3.', '2dgn.', 'gnIx<Esc>', 'gnAx<Esc>']
g['gn'] = [C(MIX, '/' + p + '<CR>' + a + b) for p in pats for a in pos for b in gn]
g['gn2'] = [C(MIX, a + b) for a in ['', '*', '#', 'w*', '?foo<CR>', '?o<CR>', '/foo/e<CR>', '/foo/e-1<CR>', '/foo/+1<CR>', '/foo/s+1<CR>', '?foo?e<CR>', '/o<CR>/foo<CR>', ':s/foo/X/<CR>', ':s/o/0/<CR>u', '/foo<CR>:noh<CR>', '/[<CR>', '/\\(<CR>', '/a\\{-}<CR>', '/日本語 foo<CR>', '/<CR>'] for b in gn] \
         + [C(t, '/' + p + '<CR>' + a + b) for t in ('foo', 'foo\n', 'a foo', 'foo a\n', '\n', 'x\n\nfoo\n\n', 'ofoo\nfoo\nfoo') for p in ('foo', 'o', 'o*', '^', '$', '\\n', 'foo\\n') for a in ('', 'G$') for b in gn[:30]]
# ---- ]p [p ]P [P
yank = ['yy', 'jyy', '2jyy', '3jyy', '4jyy', '5jyy', '6jyy', '7jyy', 'y3j', 'jy3j', '2jy4j', 'jyj', '3jyk', '5jy3j', '6jy2j', '4jy5j', 'yG', '8jykk', 'jwyiw', 'jvjy', '2jwv2jey', 'jwvj$y', 'jv$y', 'j<C-v>jly', 'jl<C-v>3j$y', '2j<C-v>jly', 'j0y$', '4jv2jy', '2jwvjy', '7jv2jly', '3jv$y', '6jv$hy', '"ayyj"byj', '2j"ayj', 'jwyl', 'jy0', '2jy^']
at = ['', 'j', '2j', '3j', '4j', '5j', '6j', '7j', '8j', 'G', 'jw', '2j$', '3jl', '5j$', 'gg', 'Gk']
put = [']p', '[p', ']P', '[P', '3]p', '2[p', ']p.', '[pj.', ']pu', ']pu<C-r>', ']p`[rX', ']p`]rX', '[p`[rX', '[p`]rX', ']p' + "'[d']", 'V]p', 'v]p', 'viw]p', 'Vj[p', 'v$[P', '"a]p', '"b[p', ']pg;rX', '[pgg`.rX', ']pix<Esc>', '2]pix<Esc>', ']p]p', 'd]px', ']p' + LT + "']", '<C-v>j]p', '<C-v>jl[p', ']pgvd', '0]p', '$[p', ']px', '[px', '3]px', ']P`[v`]rX', '3[p`[v`]rX']
g['put'] = [C(IND, y + 'gg' + a + p) for y in yank for a in at for p in put]
CT = '#include <a>\nint f() {\n    if (x) {\n#if A\n        y();\n#endif\n    }\n}\n\t# z\n'
g['putc'] = [C(CT, y + 'gg' + a + p, e) for e in ('.c', '.cpp', '.h', '.cs', '.rs', '.py', '.zig', '.sql', '.sv', '.txt', '.org', '.md', '.rkt', '.lean', '.odin', '.nix', '.glsl') for y in ('yG', '2jy3j', '3jyj', '3jyy', '4jy2j', '8jyy', 'jy4j', '3jv$y', '3jvjy', 'j$v2j$y') for a in ('', '2j', '4j', '8j') for p in (']p', '[p', '2]p', 'V]p', ']P')]
for n, cs in g.items():
    json.dump(cs, open('cases-%s.json' % n, 'w'), ensure_ascii=False)
    print(n, len(cs))
