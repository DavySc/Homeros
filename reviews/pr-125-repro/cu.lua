vim.o.lines = 10; vim.o.columns = 40
vim.api.nvim_buf_set_lines(0, 0, -1, false, {'a \\alpha b', 'y'})
vim.wo.conceallevel = 2
local ns = vim.api.nvim_create_namespace('x')
vim.api.nvim_buf_set_extmark(0, ns, 0, 2, {end_col = 8, conceal = 'α'})
vim.diagnostic.set(ns, 0, {{lnum = 0, col = 0, end_lnum = 0, end_col = 10, severity = 1, message = 'm'}}, {underline = true, virtual_text = false})
vim.cmd('normal! 2G')
vim.cmd('redraw!')
local out = {}
for c = 1, 6 do
  local a = vim.fn.screenattr(1, c)
  out[#out+1] = string.format('%d %s attr %d', c, vim.fn.screenstring(1, c), a)
end
-- which attrs carry underline: compare with a line with no diagnostic
io.open('cu.out','w'):write(table.concat(out,'\n')..'\n'..vim.inspect(vim.api.nvim__inspect_cell and {vim.api.nvim__inspect_cell(1,0,0), vim.api.nvim__inspect_cell(1,0,2), vim.api.nvim__inspect_cell(1,0,4)} or 'none')..'\n')
vim.cmd('qa!')
