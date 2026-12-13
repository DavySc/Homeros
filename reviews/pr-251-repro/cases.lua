-- fixed cases: each line of CASEFILE is "line|k1 k2 ..." ; same output as rec.lua
local bqn = os.getenv('BQN')
vim.opt.rtp:prepend(bqn .. '/editors/vim')
vim.cmd('filetype off | filetype plugin on')
vim.o.showmode = false
vim.o.expandtab, vim.o.smarttab, vim.o.autoindent = true, true, true
local out = {}
local f = vim.fn.tempname() .. '.bqn'
for c in io.lines(os.getenv('CASEFILE')) do
  local line, k = c:match('^(.-)|(.*)$')
  local ks = vim.split(k, ' ', { trimempty = true })
  vim.fn.writefile({ line, 'second' }, f)
  vim.cmd('silent edit! ' .. f)
  vim.cmd('normal! gg')
  vim.fn.setreg('a', 'a'); vim.fn.setreg('b', '\\a'); vim.fn.setreg('q', '')
  local feed = table.concat(vim.tbl_map(function(x) return x == '<' and '<lt>' or x end, ks))
  pcall(vim.api.nvim_feedkeys, vim.api.nvim_replace_termcodes('A' .. feed .. '<Esc>', true, true, true), 'xt', false)
  local hex = function(t) return (t:gsub('.', function(ch) return string.format('%02x', ch:byte()) end)) end
  local l = table.concat(vim.api.nvim_buf_get_lines(0, 0, -1, false), '$')
  out[#out + 1] = 'T ' .. hex(line) .. '\nK ' .. table.concat(ks, ' ') .. '\nR ' .. vim.api.nvim_win_get_cursor(0)[2] .. ' ' .. hex(l)
end
io.stdout:write(table.concat(out, '\n') .. '\n')
