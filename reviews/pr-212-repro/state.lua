local text = vim.split(io.open(_G.arg[1]):read('*a'), '\n'); table.remove(text)
vim.o.ignorecase=true vim.o.smartcase=true vim.o.scrolloff=6
vim.o.expandtab, vim.o.shiftwidth, vim.o.softtabstop = true, 4, 4
vim.o.wrap=false vim.o.incsearch=false
vim.bo.undolevels=-1 vim.api.nvim_buf_set_lines(0,0,-1,false,text) vim.bo.undolevels=1000
vim.cmd('clearjumps')
local k = os.getenv('KEYS'):gsub('\\e','\27'):gsub('\\o','\15'):gsub('\\r','\r'):gsub('\\R','\18'):gsub('\\t','\t'):gsub('\\v','\22')
vim.api.nvim_feedkeys(k,'tx',false)
local p = vim.fn.getpos("'`")
local j = vim.fn.getjumplist()
local s = {}
for _,e in ipairs(j[1]) do s[#s+1]=e.lnum..','..e.col end
io.stdout:write('nvim: line ['..vim.fn.getline('.')..'] ') io.stdout:write(string.format('cur %d,%d pcmark %d,%d jumps [%s] idx %d\n', vim.fn.line('.'), vim.fn.col('.')-1, p[2], p[3]-1, table.concat(s,' '), j[2]))
vim.cmd('qa!')
