local C = {''}
vim.g.clipboard = {name='fake', copy={['+']=function(l) C=l end, ['*']=function(l) C=l end},
  paste={['+']=function() return C end, ['*']=function() return C end}}
local function cmd(k)
  vim.api.nvim_feedkeys(vim.api.nvim_replace_termcodes(k .. '<Cmd>let g:got=getcmdline()<CR><C-c><Esc>', true, false, true), 'xt', false)
  print(k, vim.inspect(vim.g.got))
end
vim.fn.setreg('a', "xy\bz", 'c')
cmd(':<C-r>a')
cmd(':<C-r><C-r>a')
vim.fn.setreg('b', "p\tq\27r", 'c')
cmd(':<C-r>b')
cmd(':<C-r><C-r>b')
vim.fn.setreg('c', "u\22vw", 'c')
cmd(':<C-r>c')
cmd(':<C-r><C-r>c')
vim.fn.setreg('d', "ab\23cd", 'c')
cmd(':<C-r>d')
cmd(':<C-r><C-r>d')
cmd(':x<C-r><CR>y')
cmd(':x<C-r>éy')
C = {''}
cmd(':x<C-r>+y')
C = {'k', 'l'}
cmd(':x<C-r>+y')
vim.fn.setreg('e', {'m','n'}, 'l')
cmd(':x<C-r>ey')
cmd(':x<C-r><C-p>ey')
vim.cmd('qa!')
