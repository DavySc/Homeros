vim.o.lines = 10; vim.o.columns = 40
vim.api.nvim_buf_set_lines(0, 0, -1, false, {'a', 'b', 'c', 'd', 'e', 'f', 'g'})
vim.cmd('set number relativenumber cursorline foldmethod=manual')
vim.cmd('2,3fold')
vim.cmd('5,6fold')
local out = {}
for _, l in ipairs({2, 4, 5}) do
  vim.cmd('normal! ' .. l .. 'G')
  vim.cmd('redraw!')
  local t = {}
  for r = 1, 5 do t[#t+1] = string.format('%s:%d/%d/%d', vim.fn.screenstring(r, 5), vim.fn.screenattr(r, 2), vim.fn.screenattr(r, 5), vim.fn.screenattr(r, 30)) end
  out[#out+1] = 'cursor line ' .. l .. ' rows (char:number attr/text attr/fill attr): ' .. table.concat(t, '  ')
end
io.open('cl.out','w'):write(table.concat(out,'\n')..'\n')
vim.cmd('qa!')
