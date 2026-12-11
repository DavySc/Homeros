vim.o.swapfile = false
vim.cmd('edit t.txt')
local function run(pat, lines, ft)
  vim.fn.setreg('/', pat)
  vim.o.hlsearch = true
  vim.cmd('let v:hlsearch = 1')
  local b, w = vim.lsp.util.open_floating_preview(lines, ft, {})
  vim.cmd('redraw')
  local cfg = vim.api.nvim_win_get_config(w)
  local h, wd = vim.api.nvim_win_get_height(w), vim.api.nvim_win_get_width(w)
  local base = vim.fn.screenattr(1, 1)
  -- the float is drawn at row 1, col 1 in this headless screen (measured by dumping)
  local out = {}
  for r = 1, h do
    local line = {}
    for c = 1, wd do local ch = vim.fn.screenstring(r, c); line[#line + 1] = (ch == ' ' and '_' or ch) .. ':' .. vim.fn.screenattr(r, c) end
    out[#out + 1] = table.concat(line, ' ')
  end
  io.stdout:write('\n' .. pat .. ' => ' .. table.concat(out, ' | ') .. '\n')
  vim.api.nvim_win_close(w, true)
end
run('b', { 'b x', 'b' }, '')
run('b\\zs\\n', { 'ab', 'b', 'c' }, '')
run('a\\nb', { 'a', 'b', 'a', 'b' }, '')
run('x*', { 'ab' }, '')
run('\\(a\\|b\\)\\+', { 'aab', '', 'bba' }, 'markdown')
vim.cmd('qa!')
