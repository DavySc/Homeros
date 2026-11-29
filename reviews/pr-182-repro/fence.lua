-- usage: nvim --headless --clean -l fence.lua   (from the tree, so build/syntax/src/nvim is found)
-- Neovim with nvim-treesitter's parsers, queries and its plugin/filetypes.lua registrations for C#
vim.opt.rtp:prepend('build/syntax/src/nvim')
vim.treesitter.language.register('c_sharp', { 'cs', 'csharp' })   -- nvim-treesitter plugin/filetypes.lua line 5
for _, name in ipairs({ 'cs', 'csharp', 'c_sharp', 'c-sharp', 'cpp' }) do
  local b = vim.api.nvim_create_buf(true, false)
  vim.api.nvim_set_current_buf(b)
  vim.api.nvim_buf_set_lines(b, 0, -1, false, { '# t', '', '```' .. name, 'class A { int x = 1; }', '```' })
  vim.treesitter.start(b, 'markdown')
  local p = vim.treesitter.get_parser(b)
  p:parse(true)
  local langs = {}
  p:for_each_tree(function(_, lt) langs[#langs + 1] = lt:lang() end)
  local o = {}
  for _, x in ipairs(vim.treesitter.get_captures_at_pos(b, 3, 0)) do o[#o + 1] = x.lang .. ':' .. x.capture end
  io.write(string.format('%-8s: trees %s; "class": %s\n', name, table.concat(langs, ','), table.concat(o, ' ')))
end
