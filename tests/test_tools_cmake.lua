-- Records what Davy's my-nvim runs for SPC m m, m g, m b and :CMake
-- (lua/config/cmake.lua and ftplugin/cpp.lua) as tests/test_tools_cmake.txt,
-- which tests/test_tools_cmake.c replays without Neovim.
-- usage: MYNVIM=path/to/my-nvim nvim --headless --clean -l tests/test_tools_cmake.lua > tests/test_tools_cmake.txt
-- A line "> what ..." is a step: "tools" names the programs on $PATH (no
-- others), "edit" opens a file, "cmd" runs :CMake with its argument, "key"
-- types SPC m and its key, "files" makes empty files, "write" a file
-- holding the rest ($T the test's directory), "exe" a program that logs
-- how it ran, "dir" makes a directory, "cd" changes to one, "new" is
-- :enew, "pick" is the picker's choice.  The lines
-- after it are what the step ran, "directory|argv" ($T the test's
-- directory, a single file's binary OUT), "! message" for what it said
-- and "? select" where a picker opened.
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
-- what it says, but its progress lines and :CMake info's lines
vim.notify = function(m)
	if not (m:match('%.%.%.$') or m:match(' ok$') or m:match('^root:') or m:match('^cpp: compiling')) then say('! ' .. rel(m)) end
end
vim.ui.select = function(items, _, cb) say('? select') cb(items[pick]) end
vim.system = function(cmd, o, cb)
	local a, cwd = {}, o.cwd or T
	for i, s in ipairs(cmd) do a[i] = s == cwd and '.' or s == cwd .. '/build' and 'build' or rel(s) end
	say((rel(cwd) .. '|' .. table.concat(a, ' ')):gsub('%-o %S+', '-o OUT'))
	if cmd[2] == '-S' then put(rel(o.cwd):sub(4) .. '/build/CMakeCache.txt') end
	cb({ code = 0, stdout = '', stderr = '' })
end
-- the program run in a terminal: an executable of the File API reply, or
-- the file alone's (OUT)
Snacks = { terminal = { open = function(cmd, o)
	say(rel(o.cwd) .. '|' .. (cmd[1]:match('/cpp/') and 'OUT' or rel(table.concat(cmd, ' '))))
end } }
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
	elseif w[1] == 'files' then
		for i = 2, #w do put(w[i]) end
	elseif w[1] == 'write' or w[1] == 'exe' then
		put(w[2])
		vim.fn.writefile({ (table.concat(w, ' ', 3):gsub('%$T', T)) }, T .. '/' .. w[2])
	elseif w[1] == 'dir' then
		vim.fn.mkdir(T .. '/' .. w[2], 'p')
	elseif w[1] == 'cd' then
		vim.fn.chdir(T .. '/' .. w[2])
	elseif w[1] == 'new' then
		vim.cmd.enew()
	elseif w[1] == 'edit' then
		vim.cmd.edit(T .. '/' .. w[2])
		dofile(my .. '/ftplugin/cpp.lua')
	elseif w[1] == 'pick' then
		pick = tonumber(w[2])
	elseif w[1] == 'cmd' then
		vim.cmd('CMake ' .. table.concat(w, ' ', 2))
	else
		for _, m in ipairs(vim.api.nvim_buf_get_keymap(0, 'n')) do
			if m.lhs:sub(-2) == 'm' .. w[2] then if m.callback then m.callback() else vim.cmd(m.rhs:match('<[Cc][Mm][Dd]>(.*)<[Cc][Rr]>')) end end
		end
	end
	vim.wait(50, function() return false end)
end

for _, s in ipairs({
	'tools cmake ninja g++ gcc', 'edit p/src/deep/x.cpp', 'cmd build', 'cmd', 'key m', 'pick 3', 'key b',
	'cmd clean', 'key g', 'cmd bogus', 'edit q/a/b/y.cpp', 'tools cmake', 'key g', 'key m', 'pick 4', 'cmd type',
	'edit p/CMakeLists.txt', 'cmd clean', 'tools g++ gcc clang', 'edit r/w.cpp', 'cmd build', 'cmd', 'key m',
	'edit r/z.c', 'key m', 'edit r/v.h', 'key m', 'tools cmake clang++ clang', 'edit r/w.cpp', 'key m',
	'edit r/z.c', 'key m',
	-- the File API reply: p has three targets, one a library, and an older
	-- index naming no codemodel; q two configurations
	'tools cmake ninja g++ gcc',
	'write p/build/.cmake/api/v1/reply/index-2026-01-01T00-00-00-0000.json {"objects":[]}',
	'write p/build/.cmake/api/v1/reply/index-2026-02-01T00-00-00-0000.json {"objects":[{"kind":"cache","jsonFile":"c.json"},{"kind":"codemodel","jsonFile":"m.json"}]}',
	-- and hello listed twice, and one without artifacts
	'write p/build/.cmake/api/v1/reply/m.json {"configurations":[{"name":"Debug","targets":[{"name":"zeta","jsonFile":"t3.json"},{"name":"lib","jsonFile":"t2.json"},{"name":"hello","jsonFile":"t1.json"},{"name":"hello","jsonFile":"t1.json"},{"name":"none","jsonFile":"t5.json"}]}]}',
	'write p/build/.cmake/api/v1/reply/t5.json {"name":"none","type":"EXECUTABLE"}',
	'write p/build/.cmake/api/v1/reply/t1.json {"name":"hello","type":"EXECUTABLE","artifacts":[{"path":"src/hello"}]}',
	'write p/build/.cmake/api/v1/reply/t2.json {"name":"lib","type":"STATIC_LIBRARY","artifacts":[{"path":"liblib.a"}]}',
	'write p/build/.cmake/api/v1/reply/t3.json {"name":"zeta","type":"EXECUTABLE","artifacts":[{"path":"zeta"}]}',
	'exe p/build/src/hello',
	'write q/a/b/build/.cmake/api/v1/reply/index-1.json {"objects":[{"kind":"codemodel","jsonFile":"m.json"}]}',
	'write q/a/b/build/.cmake/api/v1/reply/m.json {"configurations":[{"name":"Debug","targets":[{"name":"qa","jsonFile":"a.json"}]},{"name":"MinSizeRel","targets":[{"name":"qb","jsonFile":"b.json"}]}]}',
	'write q/a/b/build/.cmake/api/v1/reply/a.json {"name":"qa","type":"EXECUTABLE","artifacts":[{"path":"qa"}]}',
	'write q/a/b/build/.cmake/api/v1/reply/b.json {"name":"qb","type":"EXECUTABLE","artifacts":[{"path":"bin/qb"}]}',
	'exe q/a/b/build/bin/qb',
	'edit p/src/deep/x.cpp', 'pick 1', 'key r', 'key r', 'pick 2', 'key t', 'key r', 'cmd target', 'pick 1', 'key t',
	'key r', 'key g', 'pick 2', 'key r', 'pick 1', 'cmd target', 'cmd run one  two', 'cmd build extra', 'cmd build ',
	'edit q/a/b/y.cpp', 'key r', 'key t',
	'files s/CMakeLists.txt s/a.cpp', 'edit s/a.cpp', 'key r', 'key t', 'edit r/w.cpp', 'key r', 'cmd run',
	'cd q', 'new', 'cmd build', 'cd .',
	'tools cmake', 'dir bin/ninja', 'files u/CMakeLists.txt u/a.cpp', 'edit u/a.cpp', 'cmd clean', 'key g',
}) do
	step(s)
end
vim.fn.delete(T, 'rf')
