vim.opt.rtp:append("/home/claude/rv/oil-nvim")
vim.o.swapfile = false
require("oil").setup({ watch_for_changes = true, columns = {} })
local d = vim.fn.tempname(); vim.fn.mkdir(d .. "/w", "p")
for _, n in ipairs({"b","c","d","e","f","g","h"}) do io.open(d.."/w/"..n..".txt","w"):close() end
io.open(d.."/other.txt","w"):close()
require("oil").open(d .. "/w/")
vim.wait(500, function() return false end)
vim.fn.search("g.txt")
local oilwin = vim.api.nvim_get_current_win()
vim.cmd("vsplit " .. d .. "/other.txt")
local hidden = os.getenv("HIDDEN")
if hidden then vim.api.nvim_win_close(oilwin, true) end
vim.defer_fn(function() io.open(d.."/w/aaa.txt","w"):close() end, 300)
vim.defer_fn(function()
  local f = io.open("/home/claude/rv/repro/oilout.txt","w")
  if hidden then vim.cmd("b oil://" .. d .. "/w/"); vim.wait(300, function() return false end); oilwin = vim.api.nvim_get_current_win() end
  local c = vim.api.nvim_win_get_cursor(oilwin)
  f:write(("cursor line %d: %s\n"):format(c[1], vim.api.nvim_buf_get_lines(vim.api.nvim_win_get_buf(oilwin), c[1]-1, c[1], false)[1]))
  f:close(); vim.cmd("qa!") end, 1500)
