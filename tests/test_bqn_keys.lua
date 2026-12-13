-- BQN's backslash keymap as Neovim types it: BQN's own ftplugin (its
-- keymap/bqn.vim lmaps, 'iminsert' on) in Insert mode, the reference
-- src/snip/snip.c's BQN table copies.  Pinned as in test_syntax_bqn.lua:
--   BQN=BQN nvim --headless --clean -l tests/test_bqn_keys.lua > tests/test_bqn_keys.txt
-- Each case: T the line (hex), K the keys typed after A (space-separated,
-- Neovim's notation), Esc added; R the cursor's byte column and the line
-- (hex) then.  CASES of them, 2000 by default, from SEED.
local bqn = os.getenv('BQN')
vim.opt.rtp:prepend(bqn .. '/editors/vim')
vim.cmd('filetype off | filetype plugin on')
vim.o.showmode = false
-- FEATURES.md's Insert settings, as the editor has them (sw 2 is BQN's own)
vim.o.expandtab, vim.o.smarttab, vim.o.autoindent = true, true, true
local s = tonumber(os.getenv('SEED') or '2463534242')
local function rnd(n)
  s = bit.bxor(s, bit.lshift(s, 13)); s = bit.bxor(s, bit.rshift(s, 17)); s = bit.bxor(s, bit.lshift(s, 5))
  return (s % n + n) % n
end
local keys = {}
for c in ('`1234567890-=~!@#$%^&*()_+qwertyuiop[]QWERTYUIOP{}asdfghjkl;\'\\ASDFGHJKL:"|zxcvbnm,./ZXCVBNM<>?'):gmatch('.') do keys[#keys + 1] = c end
for _ = 1, 30 do keys[#keys + 1] = '\\' end
for _, k in ipairs({ '<Space>', '<BS>', '<Left>', '<Right>', '<Tab>', 'é', '⍉' }) do keys[#keys + 1] = k end
local lines = { '', 'x ', '  a←1', '⟨1,2⟩', '\\' }
local out, n = {}, tonumber(os.getenv('CASES') or '2000')
local f = vim.fn.tempname() .. '.bqn'
for _ = 1, n do
  local line, ks = lines[rnd(#lines) + 1], {}
  for _ = 1, 1 + rnd(12) do ks[#ks + 1] = keys[rnd(#keys) + 1] end
  vim.fn.writefile({ line }, f)
  vim.cmd('silent edit! ' .. f)
  assert(vim.bo.filetype == 'bqn' and vim.bo.iminsert == 1)
  local feed = table.concat(vim.tbl_map(function(k) return k == '<' and '<lt>' or k end, ks))
  vim.api.nvim_feedkeys(vim.api.nvim_replace_termcodes('A' .. feed .. '<Esc>', true, true, true), 'xt', false)
  local hex = function(t) return (t:gsub('.', function(c) return string.format('%02x', c:byte()) end)) end
  local l = vim.api.nvim_get_current_line()
  out[#out + 1] = 'T ' .. hex(line) .. '\nK ' .. table.concat(ks, ' ') .. '\nR ' .. vim.api.nvim_win_get_cursor(0)[2] .. ' ' .. hex(l)
end
io.stdout:write(table.concat(out, '\n') .. '\n')
