-- nvim --headless -u NONE -l calls.lua : incoming/outgoing calls and setqflist with real clangd
vim.o.swapfile = false
local function qf() local t = {} for _, i in ipairs(vim.fn.getqflist()) do t[#t+1] = string.format('%s:%d:%d: %s', vim.fn.bufname(i.bufnr), i.lnum, i.col, i.text) end return t end
for _, f in ipairs({'clean.c', 'a.c', 'b.c'}) do vim.cmd('edit ' .. f) vim.bo.filetype = 'c'
  vim.lsp.start({ name = 'clangd', cmd = { 'clangd' }, root_dir = vim.fn.getcwd() }) end
vim.wait(4000, function() return false end)
vim.cmd('buffer a.c')
for _, c in ipairs({ {3, 4, 'incoming_calls'}, {3, 4, 'outgoing_calls'}, {2, 4, 'incoming_calls'}, {1, 0, 'incoming_calls'} }) do
  vim.fn.setqflist({}, 'r')
  vim.api.nvim_win_set_cursor(0, {c[1], c[2]})
  vim.cmd('messages clear')
  vim.lsp.buf[c[3]]()
  vim.wait(1500, function() return false end)
  print(c[3], c[1], c[2], vim.inspect(qf()), vim.fn.execute('messages'))
  vim.cmd('cclose | buffer a.c')
end
vim.diagnostic.setqflist()
print('setqflist', vim.inspect(qf()))
vim.cmd('copen') print(vim.inspect(vim.api.nvim_buf_get_lines(0, 0, -1, false)))
vim.cmd('qa!')
