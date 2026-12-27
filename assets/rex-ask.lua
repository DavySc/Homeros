-- Homeros's :Ask and SPC a (include/tools.h, tools_ask): puts a question in
-- the Claude Code of the pane "agent".  It replaces ask_agent in Davy's
-- %AppData%\rex\init.lua and uses that file's pane, must and TERMINAL.
-- The question is typed and only the code is pasted: Claude Code 2.1.358
-- marks a paste of more than a few lines as pasted content, not the
-- person's words (measured).  The space before it keeps "!" from running
-- the question as a shell command (measured, 3 of 3).
rex.action{
  name = "ask_agent", title = "Ask Agent", category = "Mine",
  args = { question = "string", context = "string" },
  run = function(ctx, args)
    local agent, claude = pane(ctx, "agent"), false
    local r = must(rex.block.call(TERMINAL, "program_status", { block_id = agent.id }))
    for _, s in ipairs(r.records or {}) do
      if s.app == "claude-code" then
        claude = true
        if s.state == "blocked" then error("Claude is waiting for your answer in its pane.", 0) end
      end
    end
    if not claude then error("Claude is not running in the agent pane.", 0) end
    if args.question == "" then
      must(agent:input{ parts = { { paste = args.context } } })
      must(rex.session.focus_block{ block_id = agent.id })
    else
      must(agent:input{ parts = {
        { text = " " .. args.question .. " " }, { paste = args.context }, { key = "enter" },
      } })
    end
  end,
}
