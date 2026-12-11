vim.opt.rtp:append("/home/claude/rv/oil-nvim")
vim.o.swapfile = false
require("oil").setup({ watch_for_changes = true, columns = {} })
local d = vim.fn.tempname(); vim.fn.mkdir(d .. "/w", "p")
for _, n in ipairs({"a","b","c","d","e","f","g","h"}) do io.open(d.."/w/"..n..".txt","w"):close() end
require("oil").open(d .. "/w/")
vim.wait(500, function() return false end)
local out = {}
local function show(tag)
  local c = vim.api.nvim_win_get_cursor(0)
  table.insert(out, table.concat({tag, vim.api.nvim_get_mode().mode, c[1], c[2], vim.inspect(vim.api.nvim_buf_get_lines(0,0,-1,false)), "modified", tostring(vim.bo.modified)}, " "))
end
local keys = os.getenv("KEYS1") or "GA"
local keys2 = os.getenv("KEYS2") or "xy<Esc>"
local what = os.getenv("WHAT") or "rm"
local function t(s) return vim.api.nvim_replace_termcodes(s, true, false, true) end
-- step 2 after 300ms: outside change; step 3 after 1300ms: more keys; then report
vim.defer_fn(function()
  show("before")
  if what == "rm" then for _, n in ipairs({"c","d","e","f","g","h"}) do os.remove(d.."/w/"..n..".txt") end
  else io.open(d.."/w/"..(os.getenv("NEW") or "zz")..".txt","w"):close() end
end, 300)
vim.defer_fn(function() show("after-change"); vim.api.nvim_feedkeys(t(keys2), "t", false) end, 1500)
vim.defer_fn(function() show("end"); local f = io.open("/home/claude/rv/repro/oilout.txt","w"); f:write(table.concat(out,"\n").."\n"); f:close(); vim.cmd("qa!") end, 2200)
vim.api.nvim_feedkeys(t(keys), "t", false)
