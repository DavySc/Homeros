vim.diagnostic.config({virtual_text = true, signs = true})
vim.lsp.config('clangd', {cmd = {'clangd'}, filetypes = {'c'}, root_markers = {'.git'}})
vim.lsp.enable('clangd')
vim.cmd('edit a.c')
vim.wait(8000, function() return #vim.diagnostic.get(0) > 0 end, 100)
vim.wait(500)
vim.o.lines = 12; vim.o.columns = 90; vim.cmd('redraw')
local out = {}
for r = 1, 3 do
  local s = ''
  for c = 1, 90 do s = s .. vim.fn.screenstring(r, c) end
  out[#out + 1] = s
end
io.open(OUT, 'w'):write(table.concat(out, '\n') .. '\n')
vim.cmd('qa!')
