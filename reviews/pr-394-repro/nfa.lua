-- the two cases star.py 1500 4242 found: the same pattern under Neovim's two engines
local function try(lines, pat)
  vim.api.nvim_buf_set_lines(0, 0, -1, false, lines)
  for _, e in ipairs({ '', [[\%#=1]], [[\%#=2]] }) do
    vim.fn.cursor(1, 1)
    io.write(string.format('engine %-6s search() -> line %d\n', e == '' and 'auto' or e, vim.fn.search(e .. pat, 'cw')))
  end
end
try({ '  ( ßß', '', "x 🇳🇱 'c' x\u{300}\u{301}", '𐐀x', '( 𐐀x x𝓝 ( (' }, [[\Vx 🇳🇱 'c' x]] .. '\u{300}\u{301}' .. [[\n𐐀x]])
try({ "    x𝓝 'c'", 'x𝓝 x\u{300}\u{301} foo Foo.' }, [[\Vx𝓝 x]] .. '\u{300}\u{301}' .. [[ foo Foo.]])
try({ 'xx\u{301}' }, 'xx\u{301}')
