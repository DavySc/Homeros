for _, n in ipairs({ 'a.csx', 'a.cake', 'build.cake', 'a.cs' }) do print(n, vim.filetype.match({ filename = n })) end
