vim.cmd('set noswapfile mouse=a')
vim.api.nvim_buf_set_lines(0, 0, -1, false, {'ab', 'ab', 'ab'})
local ns = vim.api.nvim_create_namespace('nvim.multicursor')
local function k(s) vim.api.nvim_feedkeys(vim.api.nvim_replace_termcodes(s, true, true, true), 't', false) end
local steps = { 'QjQjAx', '<Cmd>lua vim.api.nvim_input_mouse("move","","",0,0,0)<CR><LeftMouse><LeftRelease>', 'y', '<Esc>' }
local i = 0
local t = vim.uv.new_timer()
t:start(50, 100, vim.schedule_wrap(function()
  if i > 0 then
    local mc = {}
    for _, m in ipairs(vim.api.nvim_buf_get_extmarks(0, ns, 0, -1, {})) do mc[#mc + 1] = (m[2] + 1) .. ',' .. m[3] end
    io.stdout:write(vim.inspect(steps[i]) .. ' -> ' .. table.concat(vim.api.nvim_buf_get_lines(0, 0, -1, false), '|') .. ' cursor ' .. vim.inspect(vim.api.nvim_win_get_cursor(0)):gsub('%s+', ' ') .. ' mc ' .. table.concat(mc, ' ') .. ' mode ' .. vim.api.nvim_get_mode().mode .. '\n')
  end
  i = i + 1
  if not steps[i] then t:stop(); vim.cmd('qa!') return end
  k(steps[i])
end))
