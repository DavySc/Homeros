# nv13.py: a paste given to Neovim 0.13 as its terminal client gives it (nvim_paste), with cursors
import subprocess, os, sys, time, json, tempfile
NV = '/tmp/nv13/nvim-linux-x86_64/bin/nvim'
def run(text, steps):
    d = tempfile.mkdtemp(); sock = d + '/s'
    open(d + '/t.txt', 'w').write(text + '\n' if text else '')
    p = subprocess.Popen([NV, '--clean', '--headless', '--listen', sock, '-c', 'set noswapfile', d + '/t.txt'], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(100):
        if os.path.exists(sock): break
        time.sleep(.05)
    def ex(lua):
        open(d + '/x.lua', 'w').write(lua)
        r = subprocess.run([NV, '--clean', '--headless', '--server', sock, '--remote-expr', 'luaeval("dofile(_A)", "%s")' % (d + '/x.lua')], capture_output=True, text=True, errors='surrogateescape', timeout=20)
        return r.stdout.strip() + r.stderr.strip()
    for s in steps:
        if s[0] == 'k': ex('vim.api.nvim_input(vim.json.decode(%r)) return 1' % json.dumps(s[1]))
        else: ex('vim.api.nvim_paste(vim.json.decode(%r), true, -1) return 1' % json.dumps(s[1]))
        time.sleep(.04)
    out = ex('local mc = {} for _, m in ipairs(vim.api.nvim_buf_get_extmarks(0, vim.api.nvim_create_namespace("nvim.multicursor"), 0, -1, {})) do mc[#mc + 1] = {m[2] + 1, m[3]} end return vim.json.encode({vim.api.nvim_buf_get_lines(0, 0, -1, false), vim.api.nvim_win_get_cursor(0), vim.api.nvim_get_mode().mode, mc})')
    p.kill()
    return out
if __name__ == '__main__':
    T = 'foo bar\nfoo bar\nfoo bar\nlast'
    for name, steps in [
        ('insert, paste XY at 3 cursors', [('k', 'QjQji'), ('p', 'XY'), ('k', '<Esc>')]),
        ('insert, typed XY at 3 cursors', [('k', 'QjQjiXY<Esc>')]),
        ('insert, paste A\\nB', [('k', 'QjQji'), ('p', 'A\nB'), ('k', '<Esc>')]),
        ('insert, typed then paste', [('k', 'QjQjia'), ('p', 'XY'), ('k', 'b<Esc>')]),
        ('normal, paste XY', [('k', 'QjQj'), ('p', 'XY')]),
        ('normal, paste A\\nB', [('k', 'QjQj'), ('p', 'A\nB')]),
        ('normal, paste L\\n', [('k', 'QjQj'), ('p', 'L\n')]),
        ('normal paste then x', [('k', 'QjQj'), ('p', 'XY'), ('k', 'x')]),
        ('visual, paste XY', [('k', 'QjQjve'), ('p', 'XY')]),
        ('insert A, paste, typed', [('k', 'QjQjA'), ('p', 'XY'), ('k', '!<Esc>')]),
        ('replace, paste XY', [('k', 'QjQjR'), ('p', 'XY'), ('k', '<Esc>')]),
        ('insert paste then .', [('k', 'QjQji'), ('p', 'XY'), ('k', '<Esc>gQG.')]),
        ('insert paste then u', [('k', 'QjQji'), ('p', 'XY'), ('k', '<Esc>u')]),
    ]:
        print(name, '|', run(T, steps))
