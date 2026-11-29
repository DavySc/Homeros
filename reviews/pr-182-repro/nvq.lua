-- how long Neovim takes to compile a language's highlights query, first use in a fresh process
-- usage: nvim --headless --clean -l nvq.lua LANG
vim.opt.rtp:prepend('build/syntax/src/nvim')
local t = vim.uv.hrtime()
vim.treesitter.query.get(arg[1], 'highlights')
io.write(string.format('%s %.1f ms\n', arg[1], (vim.uv.hrtime() - t) / 1e6))
