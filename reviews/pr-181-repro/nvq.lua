vim.opt.rtp:prepend('build/syntax/src/nvim')
local l = arg[1]
local t0 = vim.uv.hrtime()
vim.treesitter.language.add(l)
local t1 = vim.uv.hrtime()
vim.treesitter.query.get(l, 'highlights')
local t2 = vim.uv.hrtime()
io.write(string.format('%s: language %.1f ms, highlights query %.1f ms\n', l, (t1 - t0) / 1e6, (t2 - t1) / 1e6))
