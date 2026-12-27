-- A stand-in for Rex (tests/flow_ask.txt): `rex do ask_agent --args -` runs
-- assets/rex-ask.lua, the text Davy installs, against a pane "agent" and
-- keeps what the pane is sent in the file "pane" and the focus in "focus".
-- What Claude tells of itself is the word in the file "claude" (none: its
-- pane shows the shell); another program there always tells of itself too.  The calls are those of Rex's Lua reference
-- (superlogical.com/rex/docs/reference/lua) and the helpers those of Davy's
-- init.lua; the records' fields are a hypothesis until it ran in Rex.
-- usage: nvim -l rex.lua ASK.LUA do ask_agent --args -
assert(table.concat(arg, " ", 2) == "do ask_agent --args -")
local function save(name, s) local f = assert(io.open(name, "a")) f:write(s) f:close() end

TERMINAL = "com.superlogical.terminal"
function must(value, err) if value == nil then error(err or "unknown error", 0) end return value end
function pane(ctx, label)
  assert(ctx.session_id == "s1")
  if label ~= "agent" then error("No pane labelled " .. label .. " here. Open the dev layout first.", 0) end
  return { id = "b2", input = function(_, o)
    for _, p in ipairs(o.parts) do save("pane", p.text or p.paste or "<" .. p.key .. ">\n") end
    return {}
  end }
end
local action
rex = {
  action = function(a) action = a end,
  block = { call = function(kind, what, o)
    assert(kind == TERMINAL and what == "program_status" and o.block_id == "b2")
    local f = io.open("claude")
    local r = { { app = "other", state = "blocked" } }
    if f then table.insert(r, 1, { app = "claude-code", state = f:read("l") }) end
    return { records = r }
  end },
  session = { focus_block = function(o) save("focus", o.block_id) return {} end },
}
dofile(arg[1])
local args = vim.json.decode(io.read("a"))
for k in pairs(args) do assert(action.args[k] == "string") end
local ok, err = pcall(action.run, { session_id = "s1", block_id = "b1" }, args)
if not ok then io.stderr:write(err, "\n") os.exit(1) end
