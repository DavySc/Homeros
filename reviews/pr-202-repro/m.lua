vim.o.conceallevel=2 vim.o.concealcursor='n'
vim.fn.matchaddpos('Conceal', {{1,3,6}}, 10, -1, {conceal='α'})
out={}
function S(tag) vim.cmd('redraw!') local s={} for c=1,10 do s[#s+1]=vim.fn.screenstring(1,c) end out[#out+1]=tag..': '..table.concat(s) end
S('normal')
vim.api.nvim_feedkeys('i','nx',false)
vim.cmd('startinsert') 
vim.api.nvim_feedkeys(vim.api.nvim_replace_termcodes('i<Cmd>lua S("insert")<CR><Esc>v<Cmd>lua S("visual")<CR><Esc>:<Cmd>lua S("cmdline")<CR><Esc>',true,false,true),'nx',false)
io.open("/tmp/r/m.out","w"):write(table.concat(out,"\n").."\n") vim.cmd("qa!")
