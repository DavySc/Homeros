vim.o.swapfile = false
for _, n in ipairs({10000, 10001}) do
  local p = '/tmp/nv3_' .. n .. '.txt'
  local function put(extra) local f = io.open(p, 'w') for i = 1, n do f:write('line ' .. i .. '\n') end f:write(extra) f:close() end
  put('')
  vim.cmd('edit ' .. p)
  vim.uv.sleep(1100) 
  local f = io.open(p, 'w') for i = 1, n do f:write('LINE ' .. i .. '\n') end f:close()
  vim.cmd('checktime')
  print(string.format('nvim: %d lines reloaded: first line %s, undo seq_last %d\n', n, vim.fn.getline(1), vim.fn.undotree().seq_last))
end
vim.cmd('qa!')
