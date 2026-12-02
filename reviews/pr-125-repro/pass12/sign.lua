vim.o.swapfile=false
vim.api.nvim_buf_set_lines(0,0,-1,false,{'a','b','c','d','e'})
vim.o.number=true
local ns=vim.api.nvim_create_namespace('x')
local where=tonumber(os.getenv('AT'))
vim.api.nvim_buf_set_extmark(0,ns,where,0,{sign_text='G',sign_hl_group='Error'})
vim.cmd('2,4fold')
vim.cmd('redraw')
local out={}
for r=1,5 do local s='' for c=1,24 do s=s..vim.fn.screenstring(r,c) end out[#out+1]=s end
io.stdout:write(table.concat(out,'\n')..'\n')
vim.cmd('qa!')
