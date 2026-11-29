vim.opt.rtp:prepend('build/syntax/src/nvim')
vim.cmd('edit ' .. arg[1])
vim.treesitter.start(0, 'cpp')
local p = vim.treesitter.get_parser(0)
p:parse(true)
local langs = {}
p:for_each_tree(function(_, lt) langs[lt:lang()] = (langs[lt:lang()] or 0) + 1 end)
io.write('trees: ', vim.inspect(langs):gsub('\n', ' '), '\n')
for _, pos in ipairs({ {0, 22, 'local'}, {0, 32, '1'}, {1, 19, 'local (no delimiter)'} }) do
  local c = vim.treesitter.get_captures_at_pos(0, pos[1], pos[2])
  local o = {}
  for _, x in ipairs(c) do o[#o + 1] = x.lang .. ':' .. x.capture end
  io.write(pos[3], ': ', table.concat(o, ' '), '\n')
end
