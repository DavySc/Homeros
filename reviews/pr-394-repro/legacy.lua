-- nvim --headless --clean -l legacy.lua OUT: code points c for which the pattern c alone matches " "..c at 0
-- (NFA_COMPOSING with no base: utf_iscomposing_legacy(c) and c joins the space in the text)
local f = io.open(arg[1], 'w')
for c = 0x80, 0x10ffff do
  if c < 0xd800 or c > 0xdfff then
    local ch = vim.fn.nr2char(c)
    local ok, r = pcall(vim.fn.match, ' ' .. ch, ch)
    if ok and r == 0 then f:write(string.format('%04X\n', c)) end
  end
end
f:close()
