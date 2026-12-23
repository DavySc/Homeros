"""PR 281: a wheel notch between keys, ours (wheel_drv) against nvim 0.12.7.
Usage: python3 compare.py WHEEL_DRV"""
import json, os, re, subprocess, sys, tempfile
TEXT = '\tone\n\ttwo\n\tthree\n\tfour\n\tfive\n\tsix\n'
PRE = ['2G<', '2G>', '2Gd', '2G2d', '2G"ad', '2Gg~', '2Gc', '2Gy', '2G3', '2G"a', '2Gv<Esc>d', '2GVj<Esc>d']
POST = ['j', '<', 'dd', 'yyP', '"ap', 'k']
cases = [(p, w, q) for p in PRE for w in ('', 'U', 'D') for q in POST]
def ours(drv, keys):
    nums = []
    for t in re.findall(r'<Esc>|<W[UD]>|.', keys):
        if t == '<Esc>': nums.append('27')
        elif t.startswith('<W'): nums.append('%d 0 5' % (-4 if t[2] == 'U' else -5))
        else: nums.append(str(ord(t)))
    with tempfile.NamedTemporaryFile('w', suffix='.txt', delete=False) as f: f.write(TEXT)
    r = subprocess.run([drv, f.name], input=' '.join(nums), capture_output=True, text=True)
    os.unlink(f.name)
    j = json.loads(r.stdout)
    return '|'.join(j['lines']), j['cursor'][0], j['cursor'][1]
lua = r'''
local out = {}
for line in io.lines(arg[1]) do
  vim.cmd('enew!'); vim.bo.swapfile = false
  for _, r in ipairs(vim.split('"abcdefghijklmnopqrstuvwxyz0123456789-', '')) do vim.fn.setreg(r, {}) end
  vim.api.nvim_buf_set_lines(0, 0, -1, false, vim.split(TEXT, '\n', {trimempty=true}))
  vim.api.nvim_win_set_cursor(0, {1, 0})
  local k = line:gsub('<WU>', '<ScrollWheelUp>'):gsub('<WD>', '<ScrollWheelDown>')
  vim.api.nvim_feedkeys(vim.api.nvim_replace_termcodes(k, true, false, true), 'xt', false)
  local c = vim.api.nvim_win_get_cursor(0)
  out[#out+1] = table.concat(vim.api.nvim_buf_get_lines(0, 0, -1, false), '|') .. '#' .. c[1] .. '#' .. c[2]
end
local f = io.open(arg[2], 'w'); f:write(table.concat(out, '\n') .. '\n'); f:close()
vim.cmd('qa!')
'''.replace('TEXT', repr(TEXT).replace("'", '"'))
d = tempfile.mkdtemp()
keys = [p + ('<W%s>' % w if w else '') + q for p, w, q in cases]
open(d + '/k', 'w').write('\n'.join(keys) + '\n'); open(d + '/l.lua', 'w').write(lua)
subprocess.run(['nvim', '--clean', '--headless', '-n', '-l', d + '/l.lua', d + '/k', d + '/o'], check=True, capture_output=True)
nv = [l.rsplit('#', 2) for l in open(d + '/o').read().splitlines()]
bad = 0
for k, n in zip(keys, nv):
    o = ours(sys.argv[1], k)
    if (o[0], o[1], o[2]) != (n[0], int(n[1]), int(n[2])):
        bad += 1; print('DIFF %-22s nvim %s %s,%s  ours %s %s,%s' % (k, n[0], n[1], n[2], *o))
print('%d cases, %d differ' % (len(keys), bad))
