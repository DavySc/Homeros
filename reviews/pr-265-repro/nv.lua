-- what Neovim does with buffer-local Normal maps \\ \i \r (lean.nvim's): hits, line, cursor
local out = io.open(arg[2], 'w')
for l in io.lines(arg[1]) do
  vim.cmd('enew!')
  vim.api.nvim_buf_set_lines(0, 0, -1, false, { 'a\\b\\c ∧ d', 'second' })
  vim.g.h = ''
  for _, k in ipairs { '\\\\', '\\i', '\\r' } do
    vim.keymap.set('n', k, function() vim.g.h = vim.g.h .. k:sub(2) end, { buffer = true })
  end
  vim.api.nvim_win_set_cursor(0, { 1, 0 })
  if l ~= 'ZZ' then
    local ok = pcall(vim.api.nvim_feedkeys, vim.api.nvim_replace_termcodes(l, true, false, true), 'tx', false)
    vim.cmd('silent! stopinsert')
    local p = vim.api.nvim_win_get_cursor(0)
    out:write(string.format('%s\t%s\t%s\t%d:%d\n', l, vim.g.h, table.concat(vim.api.nvim_buf_get_lines(0, 0, -1, false), '|'), p[1], p[2]))
  end
end
out:close()
vim.cmd('qa!')
