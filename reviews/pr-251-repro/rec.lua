-- reviewer's recorder: as tests/test_bqn_keys.lua, but the keys after A come
-- from KEYS (space separated, weights by repeating) and may leave Insert mode;
-- a second line "second" follows, and R is the whole buffer, lines joined by $
local bqn = os.getenv('BQN')
vim.opt.rtp:prepend(bqn .. '/editors/vim')
vim.cmd('filetype off | filetype plugin on')
vim.o.showmode = false
vim.o.expandtab, vim.o.smarttab, vim.o.autoindent = true, true, true
local s = tonumber(os.getenv('SEED') or '2463534242')
local function rnd(n)
  s = bit.bxor(s, bit.lshift(s, 13)); s = bit.bxor(s, bit.rshift(s, 17)); s = bit.bxor(s, bit.lshift(s, 5))
  return (s % n + n) % n
end
local keys = vim.split(os.getenv('KEYS'), ' ', { trimempty = true })
local lines = { '', 'x ', '  a←1', '⟨1,2⟩', '\\', 'abcdef', 'a\\a' }
local out, n = {}, tonumber(os.getenv('CASES') or '2000')
local f = vim.fn.tempname() .. '.bqn'
for _ = 1, n do
  local line, ks = lines[rnd(#lines) + 1], {}
  for _ = 1, 1 + rnd(tonumber(os.getenv('LEN') or '12')) do ks[#ks + 1] = keys[rnd(#keys) + 1] end
  vim.fn.writefile({ line, 'second' }, f)
  vim.cmd('silent edit! ' .. f)
  vim.cmd('normal! gg')
  vim.fn.setreg('a', 'a'); vim.fn.setreg('b', '\\a'); vim.fn.setreg('q', '')
  assert(vim.bo.filetype == 'bqn' and vim.bo.iminsert == 1)
  local feed = table.concat(vim.tbl_map(function(k) return k == '<' and '<lt>' or k end, ks))
  local ok = pcall(vim.api.nvim_feedkeys, vim.api.nvim_replace_termcodes('A' .. feed .. '<Esc>', true, true, true), 'xt', false)
  local hex = function(t) return (t:gsub('.', function(c) return string.format('%02x', c:byte()) end)) end
  local l = table.concat(vim.api.nvim_buf_get_lines(0, 0, -1, false), '$')
  out[#out + 1] = 'T ' .. hex(line) .. '\nK ' .. table.concat(ks, ' ') .. '\nR ' .. vim.api.nvim_win_get_cursor(0)[2] .. ' ' .. hex(l)
  vim.cmd('silent! normal! \27')
end
io.stdout:write(table.concat(out, '\n') .. '\n')
