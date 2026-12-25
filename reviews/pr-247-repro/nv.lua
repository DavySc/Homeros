vim.o.swapfile=false
vim.cmd('edit /tmp/rv/fl/alone.txt')
local top = vim.api.nvim_get_current_win()
vim.cmd('botright 14new')
local w = vim.api.nvim_get_current_win()
local b = vim.api.nvim_get_current_buf()
vim.api.nvim_set_current_win(top)
local out = {}
for _, n in ipairs({1, 5, 13, 14, 15, 40, 300}) do
  local l = {}
  for i = 1, n do l[i] = 'x' .. i end
  vim.api.nvim_buf_set_lines(b, -1, -1, false, l)
  vim.api.nvim_win_set_cursor(w, { vim.api.nvim_buf_line_count(b), 0 })
  vim.cmd('redraw')
  out[#out+1] = n .. ': lines ' .. vim.api.nvim_buf_line_count(b) .. ' top ' .. vim.fn.line('w0', w) .. ' bot ' .. vim.fn.line('w$', w)
end
vim.fn.writefile(out, '/tmp/rv/nv.out')
vim.cmd('qa!')
