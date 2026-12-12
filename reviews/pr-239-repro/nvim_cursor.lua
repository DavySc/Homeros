-- cursor and undo after an autoread reload, for comparison
local p = vim.env.RVF
vim.o.swapfile = false
local function put(n) local f = io.open(p, 'w') for i = 1, n do f:write('line ' .. i .. ' of the file, with some text\n') end f:close() end
put(1000)
vim.cmd('edit ' .. p)
vim.api.nvim_win_set_cursor(0, {500, 3})
vim.uv.sleep(1100) put(1001) vim.cmd('checktime')
local c = vim.api.nvim_win_get_cursor(0)
print(string.format('same-size reload: cursor %d,%d lines %d modified %s\n', c[1], c[2], vim.fn.line('$'), tostring(vim.bo.modified)))
vim.cmd('normal! u') c = vim.api.nvim_win_get_cursor(0)
print(string.format('  u: cursor %d,%d lines %d modified %s\n', c[1], c[2], vim.fn.line('$'), tostring(vim.bo.modified)))
vim.cmd('normal! \18') c = vim.api.nvim_win_get_cursor(0)
print(string.format('  C-r: cursor %d,%d lines %d modified %s\n', c[1], c[2], vim.fn.line('$'), tostring(vim.bo.modified)))
vim.api.nvim_win_set_cursor(0, {500, 3})
vim.uv.sleep(1100) put(3) vim.cmd('checktime')
c = vim.api.nvim_win_get_cursor(0)
print(string.format('truncated: cursor %d,%d lines %d\n', c[1], c[2], vim.fn.line('$')))
vim.cmd('normal! u') c = vim.api.nvim_win_get_cursor(0)
print(string.format('  u: cursor %d,%d lines %d modified %s\n', c[1], c[2], vim.fn.line('$'), tostring(vim.bo.modified)))
vim.cmd('qa!')
