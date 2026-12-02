vim.opt.rtp:prepend("/home/claude/ext/oil.nvim")
vim.o.swapfile = false
require("oil").setup({ view_options = { show_hidden = true } })
local function wait() vim.wait(300, function() return false end) end
local function show(tag) io.write(tag, ": ", vim.api.nvim_buf_get_name(0), " lines=", vim.api.nvim_buf_line_count(0), " mod=", tostring(vim.bo.modified), " [", table.concat(vim.api.nvim_buf_get_lines(0, 0, -1, false), "|"), "]\n") end
vim.cmd("edit /tmp/oref/d/a.txt"); require("oil").open(); wait(); show("open")
vim.cmd("normal! Gonew.txt"); show("edited")
vim.cmd("edit!"); wait(); show(":e!")
vim.cmd("edit oil:///"); wait(); io.write("root: ", vim.api.nvim_buf_get_name(0), "\n")
require("oil").open(); wait(); io.write("- at root: ", vim.api.nvim_buf_get_name(0), "\n")
vim.cmd("qa!")
