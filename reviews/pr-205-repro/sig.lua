local sh = { signatures = { { label = "f(int a)", documentation = "first doc", parameters = { { label = "int a", documentation = "param a doc" } } },
  { label = "f(int a, char b)", documentation = { kind = "markdown", value = "second **doc**" }, parameters = { { label = { 2, 7 }, documentation = "pa" }, { label = { 9, 15 }, documentation = "param b doc" } } } },
  activeSignature = 1, activeParameter = 1 }
local l, hl = vim.lsp.util.convert_signature_help_to_markdown_lines(sh, "c", { "(", "," })
for _, x in ipairs(l) do io.write(x, "\n") end
io.write(vim.inspect(hl), "\n")
