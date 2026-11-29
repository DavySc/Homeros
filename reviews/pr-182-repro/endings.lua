-- every ending Neovim 0.12 calls cs: nvim --headless --clean -l endings.lua
local o = {}
for _, e in ipairs({ 'cs', 'csx', 'cake', 'csproj', 'razor', 'cshtml', 'sln', 'slnx', 'props', 'xaml', 'editorconfig', 'resx' }) do
  o[#o + 1] = e .. '=' .. (vim.filetype.match({ filename = 'a.' .. e }) or '-')
end
print(table.concat(o, ' '))
local n = {}
for ext, ft in pairs(vim.filetype.inspect and vim.filetype.inspect().extension or {}) do if ft == 'cs' then n[#n + 1] = ext end end
print('cs endings: ' .. table.concat(n, ' '))
