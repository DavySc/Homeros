local p = arg and arg[1] or vim.env.RVF
vim.o.swapfile = false
vim.cmd('edit ' .. p)
local function rss() for l in io.lines('/proc/self/status') do local v = l:match('VmRSS:%s+(%d+)') if v then return math.floor(v/1000) end end end
for i = 1, 20 do
  local f = io.open(p, 'a') f:write('appended ' .. i .. '\n') f:close()
  vim.cmd('checktime')
  if i == 1 or i % 5 == 0 then print(string.format('nvim: reload %d: lines %d RSS %d MB undo seq %d\n', i, vim.fn.line('$'), rss(), vim.fn.undotree().seq_cur)) end
end
vim.cmd('qa!')
