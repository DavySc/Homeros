-- BQN's colours as Neovim paints them: BQN's own Vim syntax file under
-- Catppuccin Mocha, the reference src/syntax/bqn.c copies (Neovim 0.12
-- has no BQN of its own).  Both pinned:
--   git clone https://github.com/mlochbaum/BQN && git -C BQN checkout 9bcc2c5427ae1ae3a42e863348d52a9b57cda3b1
--   git clone https://github.com/catppuccin/nvim cat && git -C cat checkout edefef779ab08ce1a4a404713e3012b0d202bd35
--   BQN=BQN CAT=cat nvim --headless --clean -l tests/test_syntax_bqn.lua > tests/test_syntax_bqn.txt
-- Cases: the hand ones below, slices of the BQN repository's own .bqn
-- files and random text from BQN's tokens (CASES of them, 1500 by
-- default, from SEED), in tests/colours.h's format: P the palette of
-- colour/style (1 italic, 2 bold, 4 underline, 8 strikethrough), then per
-- case T (hex) and C (colour runs, newlines left out).
local bqn, cat = os.getenv('BQN'), os.getenv('CAT')
vim.opt.rtp:prepend(bqn .. '/editors/vim')
vim.opt.rtp:prepend(cat)
require('catppuccin').setup({ flavour = 'mocha' })
vim.cmd('colorscheme catppuccin-mocha | syntax on')

-- a 32-bit xorshift (LuaJIT's bit ops are 32-bit)
local s = tonumber(os.getenv('SEED') or '2463534242')
local function rnd(n)
  s = bit.bxor(s, bit.lshift(s, 13)); s = bit.bxor(s, bit.rshift(s, 17)); s = bit.bxor(s, bit.lshift(s, 5))
  return (s % n + n) % n
end

local cases = {
  '"a""b" x', "'a' 'ab' '\"' ' '", '1.5e¯3i2 ¯∞ π_ 2e x 1.x 1_000 ¯_2 3E4 2I3 ¯', '•Show •show •_x •_x_ • 𝕣 _𝕣 _𝕣_ 𝕨 _a_b _ _1',
  '\\ $ ¯ a.b #c', '"multi\nline"x', 'F←{𝕊𝕩: 𝕨 + 𝕩 ; ⟨⟩‿[]} ⋄ a,b ← 1‿2 # c', "'''x' '", '˙˜˘¨⌜⁼´˝` ∘○⊸⟜⌾⊘◶⎉⚇⍟⎊ · @ ⍕⍎ ?:;()',
  'aB_c9π∞¯x Abc _abc_d_ e1 i2 a¯1', '"unclosed\n\nstill" "', '\t \r x',
}
local tok = { '\n', ' ', '  ', '#', '"', "'", '""', 'a', 'x1', 'F', 'Abc', '_m', '_d_', '•', '•Show', '•_x', '𝕣', '_𝕣', '_𝕣_', '𝕨', '𝕩', '𝕊', '𝔽',
  '0', '12', '1.5', '¯', '¯3', 'π', '∞', 'e', 'E', 'i', '1e3', '1e¯2', '2i3', '_', '.', '·', '@', '←', '⇐', '↩', '→', '{', '}', '⟨', '⟩', '[', ']', '‿',
  '(', ')', ':', ';', '?', '⋄', ',', '+', '-', '×', '⌽', '⍉', '/', '˜', '¨', '´', '`', '∘', '⊸', '⎊', '⚇', '\\', '$', '%', 'é', '\t' }
local files = vim.fn.sort(vim.fn.globpath(bqn, '**/*.bqn', false, true))
local n = tonumber(os.getenv('CASES') or '1500')
for k = 1, n do
  if k % 3 == 0 then
    local t = {}
    for _ = 1, rnd(60) do t[#t + 1] = tok[rnd(#tok) + 1] end
    cases[#cases + 1] = table.concat(t)
  else
    local f = table.concat(vim.fn.readfile(files[rnd(#files) + 1]), '\n')
    local lines = vim.split(f, '\n')
    local a = rnd(#lines) + 1
    cases[#cases + 1] = table.concat(lines, '\n', a, math.min(#lines, a + rnd(30)))
  end
end

local pal, out = {}, {}
local function key(l, c)
  local id = vim.fn.synIDtrans(vim.fn.synID(l, c, 1))
  local fg = vim.fn.synIDattr(id, 'fg#'):gsub('#', ''):upper()
  if fg == '' then fg = 'CDD6F4' end
  local st = (vim.fn.synIDattr(id, 'italic') == '1' and 1 or 0) + (vim.fn.synIDattr(id, 'bold') == '1' and 2 or 0)
    + (vim.fn.synIDattr(id, 'underline') == '1' and 4 or 0) + (vim.fn.synIDattr(id, 'strikethrough') == '1' and 8 or 0)
  local k = fg .. '/' .. st
  if not pal[k] then pal[#pal + 1] = k; pal[k] = string.char(96 + #pal) end
  return pal[k]
end
vim.bo.filetype = 'bqn'
for _, t in ipairs(cases) do
  local lines = vim.split(t, '\n')
  vim.api.nvim_buf_set_lines(0, 0, -1, false, lines)
  vim.cmd('syntax sync fromstart')
  local runs, last, m = {}, nil, 0
  for l, line in ipairs(lines) do
    for c = 1, #line do
      local k = key(l, c)
      if k ~= last and last then runs[#runs + 1] = last .. m; m = 0 end
      last, m = k, m + 1
    end
  end
  if last then runs[#runs + 1] = last .. m end
  out[#out + 1] = 'T ' .. t:gsub('.', function(ch) return string.format('%02x', ch:byte()) end)
  out[#out + 1] = 'C ' .. table.concat(runs, ' ')
end
local p = {}
for i, k in ipairs(pal) do p[i] = string.char(96 + i) .. '=' .. k end
io.stdout:write('P ' .. table.concat(p, ' ') .. '\n' .. table.concat(out, '\n') .. '\n')
