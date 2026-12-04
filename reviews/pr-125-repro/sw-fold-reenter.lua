LV = {'0','>1','1','1','0','0'}
function FE(l) return LV[l] or '0' end
vim.o.hidden = HID
vim.cmd('edit x.txt')
vim.wo.foldmethod = 'expr'; vim.wo.foldexpr = 'v:lua.FE(v:lnum)'; vim.wo.foldlevel = 99
vim.cmd('redraw')
local out = {}
out[#out+1] = 'start closed(3)=' .. vim.fn.foldclosed(3)
vim.cmd('2foldclose')
out[#out+1] = 'after foldclose closed(3)=' .. vim.fn.foldclosed(3)
vim.cmd('edit y.txt') vim.cmd('redraw')
vim.cmd('edit x.txt') vim.cmd('redraw')
out[#out+1] = 'after :e y, :b x: fdm=' .. vim.wo.foldmethod .. ' closed(3)=' .. vim.fn.foldclosed(3)
vim.cmd('normal! zR')
vim.cmd('2foldclose')
vim.cmd('split') vim.cmd('edit y.txt') vim.cmd('edit x.txt') vim.cmd('redraw')
out[#out+1] = 'other window shows x: closed(3)=' .. vim.fn.foldclosed(3)
io.open('sw.out','w'):write(table.concat(out,'\n')..'\n')
vim.cmd('qa!')
