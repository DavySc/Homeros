-- Records what Davy's my-nvim runs for SPC m m, m g, m b and :CMake
-- (lua/config/cmake.lua and ftplugin/cpp.lua) as tests/test_tools_cmake.txt,
-- which tests/test_tools_cmake.c replays without Neovim.
-- usage: MYNVIM=path/to/my-nvim nvim --headless --clean -l tests/test_tools_cmake.lua > tests/test_tools_cmake.txt
-- A line "> what ..." is a step: "tools" names the programs on $PATH (no
-- others), "edit" opens a file, "cmd" runs :CMake with its argument, "key"
-- types SPC m and its key, "files" makes empty files, "pick" is the picker's choice.  The lines
-- after it are what the step ran, "directory|argv" ($T the test's
-- directory, a single file's binary OUT), and "! message" for an error.
local my = assert(os.getenv('MYNVIM'), 'MYNVIM=path/to/my-nvim')
package.path = my .. '/lua/?.lua;' .. package.path
local T = vim.fn.resolve(vim.fn.tempname())
vim.fn.mkdir(T .. '/bin', 'p')
vim.env.PATH = T .. '/bin'
vim.fn.chdir(T)
local function put(f)
	vim.fn.mkdir(vim.fs.dirname(T .. '/' .. f), 'p')
	vim.fn.writefile({}, T .. '/' .. f)
end
local function say(s) io.stdout:write(s, '\n') end
local files = { 'p/CMakeLists.txt', 'p/src/CMakeLists.txt', 'p/src/deep/x.cpp', 'q/CMakeLists.txt',
                'q/a/b/CMakeLists.txt', 'q/a/b/y.cpp', 'r/z.c', 'r/w.cpp', 'r/v.h' }
for _, f in ipairs(files) do put(f) end
local function rel(s) return (s:gsub(vim.pesc(T), '$T')) end
local pick
vim.notify = function(m, l) if l and l >= vim.log.levels.WARN then say('! ' .. m) end end
vim.ui.select = function(items, _, cb) cb(items[pick]) end
vim.system = function(cmd, o, cb)
	local a = {}
	for i, s in ipairs(cmd) do a[i] = s == o.cwd and '.' or s == o.cwd .. '/build' and 'build' or s end
	say(rel(o.cwd) .. '|' .. table.concat(a, ' '))
	if cmd[2] == '-S' then put(rel(o.cwd):sub(4) .. '/build/CMakeCache.txt') end
	cb({ code = 0, stdout = '', stderr = '' })
end
rawset(vim.cmd, 'make', function()
	say(rel(T) .. '|' .. rel(vim.bo.makeprg):gsub('%-o %S+', '-o OUT'):gsub('/Fe:.*', 'OUT'))
end)
local cmake = require('config.cmake')
cmake.setup()
say('# What my-nvim runs (tests/test_tools_cmake.lua; my-nvim 695e3d7, ' .. vim.fn.execute('version'):match('NVIM v[%d.]+') .. '); do not edit.')
say('> files ' .. table.concat(files, ' '))

local function step(s)
	say('> ' .. s)
	local w = vim.split(s, ' ')
	if w[1] == 'tools' then
		vim.fn.delete(T .. '/bin', 'rf')
		vim.fn.mkdir(T .. '/bin', 'p')
		for i = 2, #w do
			vim.fn.writefile({ '#!/bin/sh' }, T .. '/bin/' .. w[i])
			vim.fn.setfperm(T .. '/bin/' .. w[i], 'rwxr-xr-x')
		end
	elseif w[1] == 'edit' then
		vim.cmd.edit(T .. '/' .. w[2])
		dofile(my .. '/ftplugin/cpp.lua')
	elseif w[1] == 'pick' then
		pick = tonumber(w[2])
	elseif w[1] == 'cmd' then
		vim.cmd('CMake ' .. (w[2] or ''))
	else
		for _, m in ipairs(vim.api.nvim_buf_get_keymap(0, 'n')) do
			if m.lhs:sub(-2) == 'm' .. w[2] then if m.callback then m.callback() else vim.cmd(m.rhs:match('<[Cc][Mm][Dd]>(.*)<[Cc][Rr]>')) end end
		end
	end
	vim.wait(50, function() return false end)
end


step('tools cmake ninja g++ gcc'); step('edit p/src/deep/x.cpp')
for _, c in ipairs({'CMake build ', 'CMake build extra', 'CMake  clean', 'CMake clean|echo 1'}) do say('> ' .. c .. '$'); vim.cmd(c); vim.wait(50, function() return false end) end
step('edit r/w.cpp'); say('> CMake bogus (no project)'); vim.cmd('CMake bogus')
vim.cmd('enew'); dofile(my .. '/ftplugin/cpp.lua'); say('> unnamed, key m'); step('key m')
step('edit r/UP.C'); say('ft=' .. vim.bo.filetype); step('key m')
step('edit r/x.cc'); step('key m')
vim.fn.delete(T, 'rf')
