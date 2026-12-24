vim.lsp.config('clangd', {cmd = {'clangd'}, filetypes = {'c'}, root_markers = {'.git'}})
vim.lsp.enable('clangd')
vim.cmd('edit a.c')
vim.wait(8000, function() return #vim.diagnostic.get(0) > 0 end, 100)
vim.wait(500)
local out = {}
for l = 1, vim.api.nvim_buf_line_count(0) do
  vim.api.nvim_win_set_cursor(0, {l, 0})
  local fb, fw = vim.diagnostic.open_float()
  out[#out + 1] = '== line ' .. l
  if fb then
    for _, x in ipairs(vim.api.nvim_buf_get_lines(fb, 0, -1, false)) do out[#out + 1] = x end
    vim.api.nvim_win_close(fw, true)
  end
end
out[#out+1] = '== raw order'
for _, d in ipairs(vim.diagnostic.get(0)) do out[#out+1] = string.format('%d:%d %s', d.lnum, d.col, d.message:gsub('\n','\\n')) end
io.open(OUT or '/tmp/rp/nvim-float.txt', 'w'):write(table.concat(out, '\n') .. '\n')
vim.cmd('qa!')
