vim.o.swapfile = false
vim.cmd('edit t.txt')
vim.fn.setreg('/', 'b')
vim.o.hlsearch = true
vim.cmd('normal! n')
local function dump(tag)
  vim.cmd('redraw!')
  local out = {}
  for r = 1, 6 do
    local line = {}
    for c = 1, 12 do
      local ok, cell = pcall(vim.api.nvim__inspect_cell, 1, r - 1, c - 1)
      local ch = vim.fn.screenstring(r, c)
      local a = vim.fn.screenattr(r, c)
      line[#line + 1] = string.format('%s:%d', ch == ' ' and '_' or ch, a)
    end
    out[#out + 1] = table.concat(line, ' ')
  end
  io.stdout:write(tag .. '\n' .. table.concat(out, '\n') .. '\n')
end
dump('no float')
local b, w = vim.lsp.util.open_floating_preview({ 'x b y', '', 'bb' }, 'markdown', {})
dump('float, hlsearch on, v:hlsearch=' .. vim.v.hlsearch)
io.stdout:write('float win config relative=' .. vim.api.nvim_win_get_config(w).relative .. ' winhl=' .. vim.wo[w].winhighlight .. '\n')
vim.cmd('nohlsearch')
dump('float, after :noh')
vim.cmd('qa!')
