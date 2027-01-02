#!/usr/bin/env python3
"""Records what Neovim 0.12 makes of a language server's places and
diagnostics, for test_lsp_locs.c.
usage: RM_RTP=render-markdown.nvim:catppuccin-nvim test_lsp_locs.py N [SEED] --record FILE
       test_lsp_locs.py --serve FILE LOG   (the fake language server)
A case is one JSON line.  "loc": files (some not UTF-8 clean, CR LF, past
their end), a method and the server's answer (Location, Location[],
LocationLink[], DocumentSymbol[] nested, SymbolInformation[], null, an
"error"), URIs under "ROOT/" (some of a file never written), which the
server replaces with the case's directory; "items" is
vim.lsp.util.locations_to_items() (for a definition, each place alone,
in the server's order, as vim.lsp.tagfunc) or symbols_to_items() with
the main file m.c loaded, as [file, line, col, text] (file relative to
the case's directory, line and col from 1); after the random ones, a few
places the key cannot reach (edges()).  Then the method's key from
Neovim's defaults ("key": C-], grr, gri, grt, gO, and Davy's gd:
vim.lsp.buf.definition()) typed at "cur" with
this file as the server: "req" what it was asked, "msg" what Neovim said
last, then "list" the quickfix or location list's [file, line, col,
text] (file relative to the current directory) and "row" the cursor in
it, or "at" the file, line and column after the key and "back" after
C-o; the first such case has "caps", what the client said it takes.
"calls" (grc, grC, from SEED + 5): the items the server names (none,
one, two, null, an error) and its calls (null, none, an error, several
ranges each), as "loc"'s key.
"wsym" (SPC s s, from SEED + 6, N / 10): a query's workspace symbols,
"list" Neovim's vim.lsp.buf.workspace_symbol(); the server answers the
file opened last.
"dlist" (SPC x x, from SEED + 4): diagnostics of every severity and
some messages of several lines, sent in no order; "qf" the lines of
Neovim's quickfix window after vim.diagnostic.setqflist()'s items, none
when its cwindow opens none.  From SEED + 7 (N / 10) more files: "before"
opened before m.c, "after" after it; c.c and d.c have no diagnostics,
n.c is m.c's text with its diagnostics.
"diag": a text, diagnostics [a, z) as lsp.h keeps them, the cursor, keys
from Neovim's default maps ("]d" "[d" with a count, "]D" "[D"); "pos"
the cursor after them, "back" after C-o and "more" 0 when Neovim said
"No more valid diagnostics to move to".  "hover" (after the others, from
SEED + 1): a text, the cursor and the server's answer to K
(vim.lsp.buf.hover()): "lines" the float's, "at" its row, column, width
and height on the screen (80 x 24, with test_core_markdown.lua's
settings: Davy's render-markdown look, which sizes the float too), or
"msg" what Neovim said.  As the server it answers any
request about case k's m.c with its answer (logging the request, with
the case's directory as ROOT/, to LOG, and on initialize what the client
takes to LOG.init) and publishes its diagnostics when m.c is opened;
clangd's textDocument/switchSourceHeader gets the case's o.c."""
import concurrent.futures, json, os, random, subprocess, sys, tempfile, time, urllib.parse

LUA = r'''
local out = io.open(OUT, 'w')
for line in io.lines(IN) do
  local c = vim.json.decode(line)
  local dir = ROOT .. '/' .. c.k
  for _, n in ipairs(c.before or {}) do vim.cmd('silent edit ' .. vim.fn.fnameescape(dir .. '/' .. n)) end
  vim.cmd('silent edit ' .. vim.fn.fnameescape(dir .. '/m.c'))
  local buf = vim.api.nvim_get_current_buf()
  local r = {}
  if c.kind == 'loc' or c.kind == 'calls' or c.kind == 'wsym' then
    if c.kind == 'loc' then
    local res = vim.json.decode((vim.json.encode(c.result):gsub('ROOT/', vim.uri_from_fname(dir) .. '/')), {luanil = {object = true, array = true}})
    local items
    if type(res) ~= 'table' or vim.tbl_isempty(res) then items = {}
    elseif (vim.islist(res) and res[1] or res).name then items = vim.lsp.util.symbols_to_items(res, buf, 'utf-16')
    elseif c.method == 'textDocument/references' then items = vim.lsp.util.locations_to_items(res, 'utf-16')
    elseif c.method ~= 'textDocument/definition' then items = vim.lsp.util.locations_to_items(vim.islist(res) and res or {res}, 'utf-16')
    else   -- in the server's order, as vim.lsp.tagfunc takes them
      items = {}
      for _, l in ipairs(vim.islist(res) and res or {res}) do items[#items + 1] = vim.lsp.util.locations_to_items({l}, 'utf-16')[1] end
    end
    r.items = {}
    for _, it in ipairs(items) do
      r.items[#r.items + 1] = {it.filename:sub(#dir + 2), it.lnum, it.col, it.text}
    end
    end
    -- the key, against this file as the server (it logs what it is asked),
    -- named as the core names one: its program's name
    if client then vim.lsp.buf_attach_client(buf, client)
    else
      vim.keymap.set('n', 'gd', vim.lsp.buf.definition)   -- Davy's
      vim.keymap.set('n', 'grc', vim.lsp.buf.incoming_calls)
      vim.keymap.set('n', 'grC', vim.lsp.buf.outgoing_calls)
      client = vim.lsp.start({ name = 'python3', cmd = { 'python3', PY, '--serve', IN, LOG, 'nvim' }, root_dir = ROOT }) end
    vim.wait(5000, function() return vim.lsp.buf_is_attached(buf, client) and vim.lsp.get_client_by_id(client).initialized end)
    if not caps then caps = vim.fn.readfile(LOG .. '.init')[1]; r.caps = caps end
    vim.api.nvim_win_set_cursor(0, {c.cur[1] + 1, c.cur[2]})
    vim.cmd('messages clear | clearjumps')
    local n0 = #vim.fn.readfile(LOG)
    local sel = vim.ui.select   -- of several items the first, as the core takes it
    if type(c.prep) == 'table' and #c.prep > 1 then vim.ui.select = function(it, _, f) f(it[1]) end end
    local ok, err = pcall(vim.api.nvim_feedkeys, vim.api.nvim_replace_termcodes(c.key, true, false, true), 'x', false)
    vim.wait(5000, function() return next(vim.lsp.get_client_by_id(client).requests) == nil end)
    vim.ui.select = sel
    vim.wait(20)
    r.req = {}
    for i, l in ipairs(vim.fn.readfile(LOG)) do if i > n0 then r.req[#r.req + 1] = l end end
    local here = function() local p = vim.api.nvim_win_get_cursor(0) return {vim.fn.fnamemodify(vim.fn.bufname(), ':.'), p[1] - 1, p[2]} end
    local ms = vim.trim(vim.fn.execute('messages'))
    -- a Lua error's own words, without where and its traceback
    if ms:find('stack traceback', 1, true) then ms = ms:match('^[^\n]*'):match('.*:%d+: (.*)$') end
    r.msg = (ok and ms:match('[^\n]*$') or tostring(err):match('E%d+:.*')):gsub(vim.pesc(ROOT .. '/'), '')
    if vim.bo.buftype == 'quickfix' then
      local loc = vim.fn.getwininfo(vim.api.nvim_get_current_win())[1].loclist == 1
      r.list = {}
      for _, it in ipairs(loc and vim.fn.getloclist(0) or vim.fn.getqflist()) do
        r.list[#r.list + 1] = {vim.fn.fnamemodify(vim.fn.bufname(it.bufnr), ':.'), it.lnum, it.col, it.text}
      end
      r.row = vim.api.nvim_win_get_cursor(0)[1] - 1
      vim.cmd('cclose | lclose')
    else
      r.at = here()
      vim.api.nvim_feedkeys(vim.api.nvim_replace_termcodes('<C-o>', true, false, true), 'x', false)
      r.back = here()
    end
  elseif c.kind == 'hover' then
    if client then vim.lsp.buf_attach_client(buf, client)
    else client = vim.lsp.start({ name = 'python3', cmd = { 'python3', PY, '--serve', IN, LOG, 'nvim' }, root_dir = ROOT }) end
    vim.wait(5000, function() return vim.lsp.buf_is_attached(buf, client) and vim.lsp.get_client_by_id(client).initialized end)
    vim.api.nvim_win_set_cursor(0, {c.cur[1] + 1, c.cur[2]})
    vim.cmd('messages clear')
    if c.keys then vim.api.nvim_feedkeys(vim.api.nvim_replace_termcodes(c.keys, true, false, true), 'x', false)
    else vim.lsp.buf.hover() end
    -- moved or in another file before the answer: ctx_is_valid() drops it
    if c.move then vim.api.nvim_win_set_cursor(0, {c.move[1] + 1, c.move[2]}) end
    if c.edit then vim.cmd('silent edit ' .. vim.fn.fnameescape(dir .. '/' .. c.edit)) end
    if c.again then vim.lsp.buf.hover() end
    local fw
    vim.wait(5000, function()
      for _, w in ipairs(vim.api.nvim_list_wins()) do
        if vim.api.nvim_win_get_config(w).relative ~= '' then fw = w return true end
      end
      return vim.fn.execute('messages') ~= ''
    end)
    if fw then
      vim.cmd('redraw')   -- the compositor places it (win_float_update_position())
      r.lines = vim.api.nvim_buf_get_lines(vim.api.nvim_win_get_buf(fw), 0, -1, false)
      local p = vim.api.nvim_win_get_position(fw)
      r.at = {p[1], p[2], vim.api.nvim_win_get_width(fw), vim.api.nvim_win_get_height(fw)}
      vim.api.nvim_win_close(fw, true)
    else r.msg = vim.trim(vim.fn.execute('messages')) end
  elseif c.kind == 'sig' then
    if client then vim.lsp.buf_attach_client(buf, client)
    else client = vim.lsp.start({ name = 'python3', cmd = { 'python3', PY, '--serve', IN, LOG, 'nvim' }, root_dir = ROOT }) end
    vim.wait(5000, function() return vim.lsp.buf_is_attached(buf, client) and vim.lsp.get_client_by_id(client).initialized end)
    vim.api.nvim_win_set_cursor(0, {c.cur[1] + 1, c.cur[2]})
    vim.cmd('messages clear')
    vim.lsp.buf.signature_help()
    local fw
    vim.wait(5000, function()
      for _, w in ipairs(vim.api.nvim_list_wins()) do
        if vim.api.nvim_win_get_config(w).relative ~= '' then fw = w return true end
      end
      return vim.fn.execute('messages') ~= ''
    end)
    if fw then
      vim.cmd('redraw')
      local fb = vim.api.nvim_win_get_buf(fw)
      r.lines = vim.api.nvim_buf_get_lines(fb, 0, -1, false)
      local p = vim.api.nvim_win_get_position(fw)
      r.at = {p[1], p[2], vim.api.nvim_win_get_width(fw), vim.api.nvim_win_get_height(fw)}
      -- LspSignatureActiveParameter, as bytes of the lines joined by NL
      local ns = vim.api.nvim_get_namespaces()['nvim.lsp.signature_help']
      for _, m in ipairs(ns and vim.api.nvim_buf_get_extmarks(fb, ns, 0, -1, {details = true}) or {}) do
        local off = function(row, col) local o = 0 for i = 1, row do o = o + #r.lines[i] + 1 end return o + col end
        r.hl = {off(m[2], m[3]), off(m[4].end_row, m[4].end_col)}
      end
      vim.api.nvim_win_close(fw, true)
    else r.msg = vim.trim(vim.fn.execute('messages')):match('[^\n]*$') end
  elseif c.kind == 'edit' then
    -- grn's rename (vim.lsp.buf.rename(name)), or gra's code action
    -- (vim.lsp.buf.code_action(), vim.ui.select choosing pick); with late
    -- 1 a line typed at the top before the answer, 2 after the pick (before
    -- the command's applyEdit)
    if client then vim.lsp.buf_attach_client(buf, client)
    else client = vim.lsp.start({ name = 'python3', cmd = { 'python3', PY, '--serve', IN, LOG, 'nvim' }, root_dir = ROOT }) end
    vim.wait(5000, function() return vim.lsp.buf_is_attached(buf, client) and vim.lsp.get_client_by_id(client).initialized end)
    if c.diags then vim.wait(5000, function() return #vim.diagnostic.get(buf) == #c.diags end) end
    vim.api.nvim_win_set_cursor(0, {c.cur[1] + 1, c.cur[2]})
    vim.cmd('messages clear')
    local n0 = #vim.fn.readfile(LOG)
    vim.ui.select = function(items, opts, cb)
      r.titles = {}
      for i, it in ipairs(items) do r.titles[i] = opts.format_item(it) end
      cb(items[c.pick + 1], c.pick + 1)
      if c.late == 2 then vim.api.nvim_buf_set_lines(buf, 0, 0, false, {'late'}) end
    end
    if c.name then r.cword = vim.fn.expand('<cword>'); vim.lsp.buf.rename(c.name) else vim.lsp.buf.code_action() end
    if c.late == 1 then vim.api.nvim_buf_set_lines(buf, 0, 0, false, {'late'}) end
    vim.wait(5000, function() return next(vim.lsp.get_client_by_id(client).requests) == nil end)
    vim.wait(300, function() return false end)
    r.req = {}
    for i, l in ipairs(vim.fn.readfile(LOG)) do if i > n0 then r.req[#r.req + 1] = l end end
    r.msg = vim.trim(vim.fn.execute('messages')):match('[^\n]*$'):gsub(vim.pesc(vim.uri_from_fname(dir) .. '/'), 'ROOT/')
    r.texts = {}
    for n in pairs(c.files) do
      local b = vim.fn.bufnr(dir .. '/' .. n)
      if b > 0 and vim.api.nvim_buf_is_loaded(b) then r.texts[n] = table.concat(vim.api.nvim_buf_get_lines(b, 0, -1, false), '\n') end
    end
    local p = vim.api.nvim_win_get_cursor(0)
    -- the character's start, as the screen shows a cursor inside one
    r.at = {vim.fn.fnamemodify(vim.fn.bufname(), ':t'), p[1] - 1, p[2] + (p[2] < #vim.api.nvim_get_current_line() and vim.str_utf_start(vim.api.nvim_get_current_line(), p[2] + 1) or 0)}
    vim.cmd('silent! undo')
    r.undone = table.concat(vim.api.nvim_buf_get_lines(buf, 0, -1, false), '\n')
  elseif c.kind == 'comp' then   -- cmp's, not in Neovim: the case says what it wants
  elseif c.kind == 'dlist' then   -- the quickfix window of this file's diagnostics, as setqflist() fills it
    local ns = vim.api.nvim_create_namespace('t')
    vim.diagnostic.reset()   -- the earlier cases' too: the list takes every buffer's
    vim.diagnostic.set(ns, buf, c.nd)
    for _, n in ipairs(c.after or {}) do
      vim.cmd('silent edit ' .. vim.fn.fnameescape(dir .. '/' .. n))
      if n == 'n.c' then vim.diagnostic.set(ns, 0, vim.deepcopy(c.nd)) end
    end
    vim.diagnostic.setqflist()   -- every buffer's, then botright cwindow
    if vim.bo.buftype == 'quickfix' then r.qf = vim.api.nvim_buf_get_lines(0, 0, -1, false) else r.qf = {} end
    vim.cmd('cclose')
    vim.diagnostic.reset(ns)
  else
    local ns = vim.api.nvim_create_namespace('t')
    vim.diagnostic.reset(ns, buf)
    vim.diagnostic.set(ns, buf, c.nd)
    vim.api.nvim_win_set_cursor(0, {c.cur[1] + 1, c.cur[2]})
    vim.cmd('messages clear | clearjumps')
    vim.api.nvim_feedkeys(vim.api.nvim_replace_termcodes(c.keys, true, false, true), 'x', false)
    local p = vim.api.nvim_win_get_cursor(0)
    r.pos = {p[1] - 1, p[2]}
    r.more = vim.fn.execute('messages'):find('No more valid diagnostics', 1, true) and 0 or 1
    vim.api.nvim_feedkeys(vim.api.nvim_replace_termcodes('<C-o>', true, false, true), 'x', false)
    p = vim.api.nvim_win_get_cursor(0)
    r.back = {p[1] - 1, p[2]}
  end
  out:write(vim.json.encode(r) .. '\n')
end
out:close()
vim.cmd('qa!')
'''

WORDS = ['int', 'x', '=', '1;', 'foo', 'bar(', ')', '\t', '漢字', 'é', '😀', 'a_b', '  ']
KINDS = list(range(0, 28))

def text(r):
    lines = [' '.join(r.choice(WORDS) for _ in range(r.choice([0, 1, 3, 6, 12])))
             for _ in range(r.randint(1, 12))]
    eol = '\r\n' if r.random() < 0.15 else '\n'
    return eol.join(lines) + ('' if r.random() < 0.1 else eol)

def pos(r, t):
    """an LSP position in text t, sometimes past a line's end or the last line,
    sometimes inside a surrogate pair"""
    lines = t.split('\n')
    l = r.randrange(len(lines) + (2 if r.random() < 0.1 else 0))
    s = lines[l] if l < len(lines) else ''
    u = sum(2 if ord(ch) > 0xFFFF else 1 for ch in s)
    return {'line': l, 'character': r.randint(0, u + (3 if r.random() < 0.1 else 0))}

def rng(r, t):
    a, b = pos(r, t), pos(r, t)
    if (b['line'], b['character']) < (a['line'], a['character']): a, b = b, a
    return {'start': a, 'end': b}

NAMES = ['m.c', 'o.c', 'sub dir/ö.h', 'a%b.h', 'z.h']
GONE = 'gone.h'   # named in answers, never written

def symbol(r, t, depth):
    s = {'name': r.choice(['add', 'pt', 'x', 'λ', 'main']), 'kind': r.choice(KINDS), 'range': rng(r, t)}
    s['selectionRange'] = rng(r, t)
    if r.random() < 0.3: s['detail'] = 'int (int)'
    if r.random() < 0.1: s['deprecated'] = True
    if r.random() < 0.1: s['tags'] = [1]
    if depth < 2 and r.random() < 0.4: s['children'] = [symbol(r, t, depth + 1) for _ in range(r.randint(0, 3))]
    return s

def gen_loc(r, k):
    files = {n: text(r) for n in NAMES}
    uri = lambda n: 'ROOT/' + urllib.parse.quote(n)
    shape = r.choice(['loc1', 'locs', 'links', 'docsym', 'syminfo', 'null', 'empty', 'error'])
    name = lambda: GONE if r.random() < 0.05 else r.choice(NAMES)
    if shape in ('loc1',):
        n = name(); res = {'uri': uri(n), 'range': rng(r, files.get(n, ''))}
    elif shape == 'locs':
        res = []
        for _ in range(r.randint(1, 8)):
            n = name(); res.append({'uri': uri(n), 'range': rng(r, files.get(n, ''))})
    elif shape == 'links':
        res = []
        for _ in range(r.randint(1, 5)):
            n = r.choice(NAMES)
            res.append({'targetUri': uri(n), 'targetRange': rng(r, files[n]), 'targetSelectionRange': rng(r, files[n])})
    elif shape == 'docsym': res = [symbol(r, files['m.c'], 0) for _ in range(r.randint(1, 5))]
    elif shape == 'syminfo':
        res = []
        for _ in range(r.randint(1, 5)):
            n = 'm.c'   # Neovim takes the columns of any file's from the current buffer
            s = {'name': r.choice(['add', 'twice']), 'kind': r.choice(KINDS), 'location': {'uri': uri(n), 'range': rng(r, files[n])}}
            if r.random() < 0.5: s['containerName'] = r.choice(['', 'pt', 'ns'])
            if r.random() < 0.1: s['deprecated'] = True
            res.append(s)
    elif shape in ('null', 'error'): res = None
    else: res = []
    method = {'docsym': 'textDocument/documentSymbol', 'syminfo': 'textDocument/documentSymbol'}.get(
        shape, r.choice(['textDocument/definition', 'textDocument/references', 'textDocument/implementation', 'textDocument/typeDefinition']
                        + ['textDocument/documentSymbol'] * (shape in ('null', 'empty', 'error'))))
    key = {'textDocument/definition': r.choice(['<C-]>', 'gd']), 'textDocument/references': 'grr', 'textDocument/implementation': 'gri',
           'textDocument/typeDefinition': 'grt', 'textDocument/documentSymbol': 'gO'}[method]
    lines = files['m.c'].replace('\r\n', '\n').split('\n')
    cl = r.randrange(len(lines) - (len(lines) > 1 and lines[-1] == ''))
    lb = lines[cl].encode()
    cc = r.choice([i for i in range(len(lb)) if lb[i] & 0xC0 != 0x80] or [0])
    c = {'k': k, 'kind': 'loc', 'files': files, 'method': method, 'result': res, 'key': key, 'cur': [cl, cc]}
    if shape == 'error': c['error'] = 'boom'   # the server's answer an error
    return c

def lc(b, p):
    l = b.count(b'\n', 0, p)
    return l, p - (b.rfind(b'\n', 0, p) + 1)

def gen_diag(r, k):
    t = text(r).replace('\r\n', '\n')
    b = t.encode()
    n = len(b)
    ds = []
    for a in sorted(r.sample(range(n + 1), min(n + 1, r.choice([0, 1, 2, 3, 6])))):
        while a < n and (b[a] & 0xC0) == 0x80: a += 1
        if ds and ds[-1][0] == a: continue
        z = min(n, a + r.choice([0, 1, 4]))
        while z < n and (b[z] & 0xC0) == 0x80: z += 1
        ds.append([a, z])
    lines = t.split('\n')
    if t.endswith('\n'): lines.pop()
    cl = r.randrange(len(lines))
    lb = lines[cl].encode()
    cc = r.choice([i for i in range(len(lb)) if lb[i] & 0xC0 != 0x80] or [0])
    keys = r.choice(['', '2', '3']) + r.choice([']d', '[d']) if r.random() < 0.7 else r.choice([']D', '[D'])
    # "[D" where a diagnostic sits past its line's last character: each
    # step starts from its raw column, after itself, so Neovim takes it
    # again 2^31 times, a hang; the core stops there
    def moved(a):
        l, c = lc(b, a)
        return c > max(len(lines[min(l, len(lines) - 1)].encode()) - 1, 0)
    if keys == '[D' and any(moved(a) for a, z in ds): keys = '[d'
    nd = []
    for a, z in ds:
        (l, c), (el, ec) = lc(b, a), lc(b, z)
        nd.append({'lnum': l, 'col': c, 'end_lnum': el, 'end_col': ec, 'severity': 1, 'message': 'm'})
    return {'k': k, 'kind': 'diag', 'files': {'m.c': t}, 'diags': ds, 'nd': nd, 'cur': [cl, cc], 'keys': keys}

def gen_calls(r, k):
    """grc and grC: prepareCallHierarchy's items, then the calls of the
    first (of several, vim.ui.select() made to pick the first, as the
    core does), from (incoming) another file or to (outgoing) this one"""
    c = gen_loc(r, k)
    files, uri = c['files'], lambda n: 'ROOT/' + urllib.parse.quote(n)
    def item():
        n = GONE if r.random() < 0.05 else r.choice(NAMES)
        it = {'name': r.choice(['add', 'main', 'λ', 'twice']), 'kind': 12, 'uri': uri(n), 'range': rng(r, files.get(n, '')),
              'selectionRange': rng(r, files.get(n, ''))}
        if r.random() < 0.5: it['detail'] = 'int (int)'
        if r.random() < 0.5: it['data'] = 'ID%d' % r.randrange(99)   # clangd's
        return it
    out = r.random() < 0.5
    prep = r.choice([[item()]] * 6 + [None, [], [item(), item()]])
    res = r.choice([None, []] + ['calls'] * 6)
    if res == 'calls':
        res = []
        for _ in range(r.randint(1, 4)):
            it = item()
            on = files['m.c'] if out else files.get(urllib.parse.unquote(it['uri'][5:]), '')
            res.append({'to' if out else 'from': it, 'fromRanges': [rng(r, on) for _ in range(r.randint(0, 3))]})
    c.update(kind='calls', prep=prep, result=res, key='grC' if out else 'grc',
             method='callHierarchy/' + ('outgoing' if out else 'incoming') + 'Calls')
    c.pop('error', None)
    if r.random() < 0.15:   # the server's answer to one of the two an error
        c['error'], c['errat'] = 'boom', r.choice(['textDocument/prepareCallHierarchy', c['method']])
    return c

def gen_wsym(r, k):
    """SPC s s: workspace/symbol's SymbolInformation[] for a query (the
    picker's list is Neovim's vim.lsp.buf.workspace_symbol() quickfix list,
    of the kinds snacks keeps)"""
    c = gen_loc(r, k)
    files, uri = c['files'], lambda n: 'ROOT/' + urllib.parse.quote(n)
    res = []
    for _ in range(r.randint(0, 8)):
        n = r.choice(NAMES)
        s = {'name': r.choice(['add', 'main', 'λ', 'twice']), 'kind': r.choice([5, 6, 12, 12, 13, 23, 26]), 'location': {'uri': uri(n), 'range': rng(r, files[n])}}
        if r.random() < 0.3: s['containerName'] = 'ns'
        res.append(s)
    q = r.choice(['a', 'ma', 'x'])
    c.update(kind='wsym', result=r.choice([res] * 6 + [None]), query=q, method='workspace/symbol',
             key='<Cmd>lua vim.lsp.buf.workspace_symbol("%s")<CR>' % q)
    c.pop('error', None)
    return c

def gen_dlist(r, k):
    """SPC x x: diagnostics of each severity, some messages of several
    lines or with leading blanks, none at the same place"""
    c = gen_diag(r, k)
    msgs = ['m', '  lead', 'two\nlines', 'a\n\n   b\n', 'tab\tin', 'é 漢字']
    for d in c['nd']: d['severity'], d['message'] = r.randint(1, 4), r.choice(msgs)
    both = list(zip(c['diags'], c['nd']))   # the server's order is not the list's
    r.shuffle(both)
    c['diags'], c['nd'] = [d for d, _ in both], [n for _, n in both]
    del c['keys'], c['cur']
    return dict(c, kind='dlist')

def gen_dlist2(r, k):
    """SPC x x over several files, a clean one first; some diagnostics
    without a severity (an error, as vim.diagnostic.set() takes one)"""
    c = gen_dlist(r, k)
    for d in c['nd']:
        if r.random() < 0.2: del d['severity']
    c['files'].update({'c.c': text(r), 'd.c': text(r), 'n.c': c['files']['m.c']})
    return dict(c, before=['c.c'], after=r.choice([['d.c', 'n.c'], ['n.c', 'd.c'], ['n.c'], []]))

def md(r):
    """hover's Markdown: headings, blank lines in a row, thematic breaks,
    code blocks, long lines that wrap, CR LF, tabs, wide characters"""
    def one():
        k = r.random()
        if k < 0.1: return '#' * r.randint(1, 3) + ' ' + r.choice(WORDS)
        if k < 0.25: return ''
        if k < 0.35: return r.choice(['---', ' ***', '___', '- - -', '--', '* * *x'])
        if k < 0.45: return '```%s\n%s\n```' % (r.choice(['', 'c', 'cpp']), r.choice(WORDS))
        if k < 0.5: return ' '.join(r.choice(WORDS) for _ in range(r.randint(20, 40)))
        return ' '.join(r.choice(WORDS + ['`x`', '**b**']) for _ in range(r.randint(1, 6)))
    eol = '\r\n' if r.random() < 0.1 else '\n'
    s = eol.join(one() for _ in range(r.choice([1, 2, 4, 8, 16, 30]))) + r.choice(['', '\n', '\n\n'])
    # only blanks: Neovim 0.12 fails ("Invalid 'width'"), the core shows them
    return s if s.strip() else md(r)

def gen_hover(r, k):
    t = '\n'.join(' '.join(r.choice(WORDS) for _ in range(r.choice([0, 2, 6, 12]))) for _ in range(r.choice([3, 12, 40]))) + '\n'
    lines = t.split('\n')[:-1]
    cl = r.randrange(len(lines))
    lb = lines[cl].encode()
    cc = r.choice([i for i in range(len(lb)) if lb[i] & 0xC0 != 0x80] or [0])
    shape = r.choice(['md', 'md', 'md', 'plain', 'str', 'lang', 'list', 'null', 'empty', 'emptylist', 'nocontents'])
    c = {'md': lambda: {'kind': 'markdown', 'value': md(r)}, 'plain': lambda: {'kind': 'plaintext', 'value': md(r)},
         'str': lambda: md(r), 'lang': lambda: {'language': r.choice(['c', 'lean']), 'value': md(r)},
         'list': lambda: [r.choice([md(r), {'language': 'c', 'value': md(r)}]) for _ in range(r.randint(1, 3))],
         'empty': lambda: r.choice(['', {'kind': 'markdown', 'value': ''}]), 'emptylist': lambda: [],
         'null': lambda: None, 'nocontents': lambda: None}[shape]()
    res = None if shape == 'null' else {} if shape == 'nocontents' else {'contents': c}
    return {'k': k, 'kind': 'hover', 'files': {'m.c': t}, 'cur': [cl, cc], 'result': res}

def docs(r):
    """a signature's or parameter's documentation: none, a string, Markdown, empty"""
    return r.choice([None, None, lambda: r.choice(WORDS), lambda: {'kind': 'markdown', 'value': md(r)},
                     lambda: {'kind': 'plaintext', 'value': r.choice(WORDS)}, lambda: '', lambda: {'kind': 'markdown', 'value': ''}])

def gen_sig(r, k):
    """signature help (insert C-s): signatures whose parameters are labels
    found in the signature's (after a trigger character, once each) or
    offsets in it; documentation of each kind; the active signature and
    parameter there, out of range, or not said"""
    t = 'int x;\nint y = f(1, 2);\n'
    sigs = []
    for _ in range(r.choice([0, 1, 1, 1, 2, 3])):
        ps = [r.choice(['int a', 'char *b', 'é c', 'a', 'int']) for _ in range(r.choice([0, 1, 2, 3]))]
        name = r.choice(['f', 'add', 'ä(x)', 'int'])
        label = name + '(' + ', '.join(ps) + ')' + r.choice(['', ' -> int'])
        sig = {'label': label, 'parameters': []}
        at = label.index('(') + 1
        for q in ps:
            if r.random() < 0.3:
                b = len(label.encode()[:label.encode().index(q.encode(), len(label[:at].encode()))])
                sig['parameters'].append({'label': [b, b + len(q.encode())]})
            else: sig['parameters'].append({'label': q})
            d = docs(r)
            if d: sig['parameters'][-1]['documentation'] = d()
        d = docs(r)
        if d: sig['documentation'] = d()
        if r.random() < 0.3: sig['activeParameter'] = r.randint(-1, 3)
        sigs.append(sig)
    res = {'signatures': sigs}
    if r.random() < 0.7: res['activeSignature'] = r.randint(0, 3)
    if r.random() < 0.7: res['activeParameter'] = r.randint(0, 3)
    if r.random() < 0.05: res = None
    c = {'k': k, 'kind': 'sig', 'files': {'m.c': t}, 'cur': [1, r.randint(8, 15)], 'result': res}
    if r.random() < 0.03: c['error'] = 'boom'
    return c

EDITS = ['nn', '', 'a\nb', 'λ', 'x y', '\n']

def wsedit(r, files, names, versioned):
    """edits to files names, a few in each, none overlapping, in any order"""
    per = []
    for n in names:
        b = files[n].encode()
        ps = [p for p in range(len(b) + 1) if p == len(b) or b[p] & 0xC0 != 0x80]
        cuts = sorted(r.sample(ps, min(len(ps) // 2 * 2, r.choice([2, 2, 4, 6]))))
        es = [{'range': {'start': u16(b, cuts[i]), 'end': u16(b, cuts[i + 1])}, 'newText': r.choice(EDITS)} for i in range(0, len(cuts) - 1, 2)]
        if es and r.random() < 0.3:   # an insert where an edit starts: the tie goes by index
            a = r.choice(es)['range']['start']
            es.append({'range': {'start': a, 'end': a}, 'newText': r.choice(['t', 't\n'])})
        r.shuffle(es)
        per.append((n, es))
    uri = lambda n: 'ROOT/' + urllib.parse.quote(n)
    if versioned:
        return {'documentChanges': [{'textDocument': {'uri': uri(n), 'version': 'CUR' if n == 'm.c' else None}, 'edits': es}
                                    for n, es in per]}
    return {'changes': {uri(n): es for n, es in per}}

def gen_edit(r, k):
    """grn (a rename's WorkspaceEdit: changes, or documentChanges with the
    version the server saw or none, over the open file and others) or gra
    (code actions: Commands, CodeActions with an edit, a command, both,
    disabled; one picked; a command's edits come back as
    workspace/applyEdit while it runs); sometimes a line typed before the
    answer or the command's applyEdit (refused, versioned or not; the
    recording names the version an unversioned edit was asked at, so that
    Neovim refuses it as the core does: DESIGN.md's row)"""
    files = {n: text(r).replace('\r\n', '\n') for n in ['m.c', 'o.c', 'sub dir/ö.h']}
    lines = files['m.c'].split('\n')
    cl = r.randrange(len(lines) - (len(lines) > 1 and lines[-1] == ''))
    lb = lines[cl].encode()
    cc = r.choice([i for i in range(len(lb)) if lb[i] & 0xC0 != 0x80] or [0])
    c = {'k': k, 'kind': 'edit', 'files': files, 'cur': [cl, cc]}
    names = lambda: r.sample(list(files), r.randint(1, 3))
    if r.random() < 0.5:
        c['name'] = 'nn'
        if r.random() < 0.15: c['late'] = 1; c['result'] = wsedit(r, files, ['m.c'], r.random() < 0.5)
        else: c['result'] = r.choice([lambda: wsedit(r, files, names(), r.random() < 0.5)] * 18 + [lambda: None, lambda: {}])()
    else:
        acts = []
        for i in range(r.choice([0, 1, 2, 4])):
            title = r.choice(['Fix', 'Add #include', 'two\nlines', 'cr\r\nlf', 'λ'])
            cmd = {'title': title, 'command': r.choice(['x.apply'] * 4 + ['x.other']), 'arguments': ['ROOT/m.c', i]}
            shape = r.choice(['command', 'edit', 'both', 'actcmd', 'disabled'])
            if shape == 'command': acts.append(cmd); continue
            a = {'title': title}
            if shape in ('edit', 'both', 'disabled'): a['edit'] = wsedit(r, files, ['m.c'] + (['o.c'] if r.random() < 0.3 else []), r.random() < 0.5)
            if shape in ('both', 'actcmd'): a['command'] = cmd
            if shape == 'disabled': a['disabled'] = {'reason': 'not here'}
            if r.random() < 0.3: a['kind'] = 'quickfix'
            acts.append(a)
        c['result'] = acts
        if r.random() < 0.3: c['late'] = r.choice([1, 2])
        c['pick'] = r.randrange(len(acts)) if acts else 0
        c['cmdedit'] = wsedit(r, files, ['m.c'], r.random() < 0.5)
        # a version older than the text: refused, and yet answered applied (Neovim's pcall saw no error)
        if 'documentChanges' in c['cmdedit'] and r.random() < 0.3: c['cmdedit']['documentChanges'][0]['textDocument']['version'] = 'OLD'
        # diagnostics the server sent, some at the cursor (sent back)
        b = files['m.c'].encode()
        ls = sum(len(x) + 1 for x in b.split(b'\n')[:cl])
        c['diags'] = []
        for _ in range(r.choice([0, 1, 3])):
            a = r.choice([ls + cc, ls, r.randrange(len(b) + 1)])
            while a < len(b) and b[a] & 0xC0 == 0x80: a += 1
            z = min(len(b), a + r.choice([0, 1, 3, 9]))
            while z < len(b) and b[z] & 0xC0 == 0x80: z += 1
            d = {'range': {'start': u16(b, a), 'end': u16(b, z)}, 'severity': r.randint(1, 4), 'message': r.choice(['m', 'unused x'])}
            if r.random() < 0.5: d['code'] = r.choice(['-Wunused', 7])
            if r.random() < 0.3: d['data'] = {'fixits': [1, 'é']}
            c['diags'].append(d)
    if r.random() < 0.03: c['error'] = 'boom'
    return c


def comps():
    """Completion (cmp-nvim-lsp's, PR 205), which Neovim alone does not
    have: each case types keys (C-y accepts the first item) and says the
    text it wants, how many completion requests went out (incomplete lists
    are asked again as the word grows) and what one of them held"""
    pr = lambda **o: dict({'label': 'printf', 'insertText': 'printf', 'sortText': 'a'}, **o)
    at = lambda l, c, t: {'range': {'start': {'line': l, 'character': c}, 'end': {'line': l, 'character': c}}, 'newText': t}
    t = 'int x;\nint y;\n'
    return [
        # equal scores in sortText's order (Davy, 2027-01-01: clangd's best guess first), not the shorter or the earlier first
        {'files': {'m.c': t}, 'cur': [0, 0], 'keys': 'opri\x19', 'result': [{'label': 'print', 'sortText': 'b'}, pr()], 'want': 'int x;\nprintf\nint y;\n', 'nreq': 1},
        {'files': {'m.c': t}, 'cur': [0, 0], 'keys': 'opri\x19', 'result': [{'label': 'printb', 'sortText': 'b'}, {'label': 'printa', 'sortText': 'a'}],
         'want': 'int x;\nprinta\nint y;\n', 'nreq': 1},
        # a textEdit from the word's start
        {'files': {'m.c': t}, 'cur': [0, 0], 'keys': 'oval\x19', 'want': 'int x;\nvalue_t\nint y;\n',
         'result': [{'label': 'value_t', 'textEdit': {'range': {'start': {'line': 1, 'character': 0}, 'end': {'line': 1, 'character': 3}}, 'newText': 'value_t'}}]},
        # an additional edit above the word (clangd's #include), and one below
        {'files': {'m.c': t}, 'cur': [0, 0], 'keys': 'opri\x19', 'result': [pr(additionalTextEdits=[at(0, 0, '#include <stdio.h>\n')])],
         'want': '#include <stdio.h>\nint x;\nprintf\nint y;\n'},
        {'files': {'m.c': t}, 'cur': [0, 0], 'keys': 'opri\x19', 'result': [pr(additionalTextEdits=[at(2, 0, '#include <z.h>\n')])],
         'want': 'int x;\nprintf\n#include <z.h>\nint y;\n'},
        # a snippet's placeholders
        {'files': {'m.c': t}, 'cur': [0, 0], 'keys': 'oad\x19', 'result': [{'label': 'add', 'insertTextFormat': 2, 'insertText': 'add(${1:a}, ${2:b})'}],
         'want': 'int x;\nadd(a, b)\nint y;\n'},
        # a request cancelled by the next (a trigger character's): its late answer is not taken
        {'files': {'m.c': t}, 'cur': [0, 0], 'keys': 'ox.\x19', 'result': [{'label': 'yy'}], 'want': 'int x;\nx.yy\nint y;\n', 'nreq': 2,
         'hold': [{'label': 'zz'}]},
        # an incomplete list is asked again on every key, a complete one once
        {'files': {'m.c': t}, 'cur': [0, 0], 'keys': 'opri\x19', 'result': {'isIncomplete': True, 'items': [pr()]}, 'want': 'int x;\nprintf\nint y;\n', 'nreq': 3},
        {'files': {'m.c': t}, 'cur': [0, 0], 'keys': 'opri\x19', 'result': {'isIncomplete': False, 'items': [pr()]}, 'want': 'int x;\nprintf\nint y;\n', 'nreq': 1},
        # a trigger character JSON escapes, sent as itself
        {'files': {'m.c': '#include \n'}, 'cur': [0, 0], 'keys': 'A"', 'result': [], 'want': '#include "\n', 'nreq': 1,
         'req': '"triggerCharacter": "\\""'},
    ]

FAIL, DIE = 'content modified', 'die'

def slow():
    """Completion from a server slower than the keys (Davy, 2026-12-29):
    events [n, i, result, ms]: once the n-th request came, ms later, request
    i is answered (FAIL: with an error; DIE: the server exits); one without is never.  before: c.c
    is open too, \x1e goes there; cancels: how many requests were cancelled.
    pop: what the float beside the list
    holds then, above the cursor, at the window's bottom or under the cursor,
    rows of it where cut;
    none: no float; sig: signatureHelp's answer; \x1c types C-Space"""
    it = lambda *w: [{'label': x} for x in w]
    by = lambda **w: [{'label': x, 'sortText': s} for x, s in w.items()]
    inc = lambda *w: {'isIncomplete': True, 'items': it(*w)}
    t = 'int x;\nint y;\n'
    c = lambda **o: dict({'files': {'m.c': t}, 'cur': [0, 0]}, **o)
    doc = [{'label': ' print(int x)', 'filterText': 'print', 'insertText': 'print', 'detail': 'void', 'documentation': 'Prints x.'},
           {'label': ' printf(char *f)', 'filterText': 'printf', 'insertText': 'printf', 'detail': 'int', 'documentation': {'kind': 'markdown', 'value': 'Prints *f*.'}}]
    many = [{'label': 'pr%d' % i, 'documentation': '\n'.join('line %d' % j for j in range(30))} for i in range(20)]
    sig = lambda keys, **o: c(keys=keys, events=[[1, 1, doc]], want='int x;\npr\nint y;\n', nreq=1, **o)
    return [
        # the first letter's answer is shown, though the word has grown
        c(keys='opri\x19', events=[[2, 1, inc('printf')]], want='int x;\nprintf\nint y;\n'),
        # two requests out at most, and a third once one is answered
        c(keys='oprint', events=[], want='int x;\nprint\nint y;\n', nreq=2),
        c(keys='oprin', events=[[2, 1, inc('printf'), 350]], want='int x;\nprin\nint y;\n', nreq=3),
        # those of the word before, cancelled, do not count, though unanswered
        c(keys='oab cde', events=[], want='int x;\nab cde\nint y;\n', nreq=4),
        # an answer older than the one shown is not taken
        c(keys='opr\x19', events=[[2, 2, inc('print')], [2, 1, inc('pry')]], want='int x;\nprint\nint y;\n', nreq=2),
        # nor is it once the list shown was complete
        c(keys='opr\x19', events=[[2, 1, it('printf')], [2, 2, []]], want='int x;\nprintf\nint y;\n', nreq=2),
        # Backspace before the place last asked about asks again
        c(keys='oprin\x7f\x7f\x19', events=[[1, 1, inc('printf', 'prune')], [2, 2, inc('printf', 'prune')], [3, 3, it('printf')], [4, 4, it('prune')]],
          want='int x;\nprune\nint y;\n', nreq=4),
        # an answer after Tab picked an item does not take the choice away
        c(keys='opr\t\r', events=[[1, 1, inc('printf', 'print')], [2, 2, inc('printf', 'print'), 200]], want='int x;\nprint\nint y;\n', nreq=2),
        # C-s: the first item's signature and documentation, the picked one's
        # as Tab goes on, and none after C-s again
        sig('opr\x13', pop=['void print(int x)', 'Prints x.'], bottom=1),
        sig('opr\x13\t\t', pop=['int printf(char *f)', 'Prints *f*.'], bottom=1),
        sig('opr\x13\x13', none=1),
        # a language whose type does not go before the name: below it
        sig('opr\x13', pop=['print(int x)\nvoid\n'], bottom=1, lang='lua'),
        # a list above the cursor is not covered, though more rows are there
        dict(sig('opr\x13', pop=['line 0', 'line 29'], under=1, rows=8), files={'m.c': '\n' * 30}, cur=[12, 0], want='\n' * 13 + 'pr\n' + '\n' * 17,
             events=[[1, 1, many]]),
        # a list down to the window's last row, the cursor near its first: over the list's far half
        dict(sig('opr\x13', pop=['line 0', 'line 29'], bottom=1, rows=10), events=[[1, 1, many]]),
        # C-Space over a signature's float: C-s shows the suggestion's
        c(keys='opr\x05\x13\x1c\x13', events=[[1, 1, doc], [2, 2, doc]], sig={'signatures': [{'label': 'pr(long z)'}]}, want='int x;\npr\nint y;\n', nreq=2,
          pop=['void print(int x)', 'Prints x.'], bottom=1),
        dict(sig('opr\x13', pop=['void print(int x)', 'Prints x.']), files={'m.c': '\n' * 12}, cur=[9, 0], want='\n' * 10 + 'pr\n' + '\n' * 2),
        # five rows or more on the other side: there, though cut, not over a full list
        dict(sig('opr\x13', pop=['line 0', 'line 29'], rows=6), files={'m.c': '\n' * 30}, cur=[5, 0], want='\n' * 6 + 'pr\n' + '\n' * 24,
             events=[[1, 1, many]]),
        # the word typed in full is first, then a better match, whatever the server says
        c(keys='oprint\x19', events=[[1, 1, by(printf='a', print='b')]], want='int x;\nprint\nint y;\n'),
        c(keys='opr\x19', events=[[1, 1, by(xPr='a', print='b')]], want='int x;\nprint\nint y;\n'),
        # nothing typed: sortText's order; no sortText: the label's
        c(keys='ox.\x19', events=[[2, 2, by(bb='2', cc='1')]], want='int x;\nx.cc\nint y;\n'),
        c(keys='ox.\x19', events=[[2, 2, it('bb', 'aa')]], want='int x;\nx.aa\nint y;\n'),
        # an empty one is none; equal ones in the server's order; bytes, not letters
        c(keys='ox.\x19', events=[[2, 2, by(bb='', aa='a5')]], want='int x;\nx.aa\nint y;\n'),
        c(keys='ox.\x19', events=[[2, 2, by(cc='a', bb='a')]], want='int x;\nx.cc\nint y;\n'),
        c(keys='ox.\x19', events=[[2, 2, by(two='a', one='B')]], want='int x;\nx.one\nint y;\n'),
        # an error takes neither the list shown away nor the answer still out,
        # and the word that grew is asked about again
        c(keys='opr\x19', events=[[1, 1, inc('printf')], [2, 2, FAIL]], want='int x;\nprintf\nint y;\n', nreq=2),
        c(keys='opr\x19', events=[[2, 1, FAIL], [2, 2, inc('printf')]], want='int x;\nprintf\nint y;\n', nreq=2),
        c(keys='opr\x19', events=[[2, 2, FAIL], [2, 1, inc('printf')]], want='int x;\nprintf\nint y;\n', nreq=2),
        c(keys='oprin', events=[[2, 1, FAIL, 350]], want='int x;\nprin\nint y;\n', nreq=3),
        # a new word cancels its own file's questions, not another's
        c(files={'m.c': t, 'c.c': t}, before=1, keys='opr\x1b\x1eopr\x1b\x1e0Cpr', events=[], want='int x;\npr\nint y;\n', nreq=6, cancels=2),
        # the server died: the list shown stays (the last two cases: no server after it)
        c(keys='opr\x19', events=[[1, 1, inc('printf')], [2, 2, DIE]], want='int x;\nprintf\nint y;\n', nreq=2),
        # and its list is not called incomplete: nobody is left to ask
        c(keys='', events=[[1, 1, DIE]], want=t, gone=1),
    ]

def picks():
    """Code actions for a selection (Davy, 2027-01-01: on par with CLion).
    The range asked about and its diagnostics are Neovim 0.12's code_action()
    (read in its source, not recorded: hypothesis); the edits are clangd
    23.1.5's own (recorded), the new name typed in place and the layout
    ours.  keys from cur, name typed once the edit is in; then's first keys
    rename (ren, the server's answer), its second follow, after is the text
    then; all undone at last"""
    e = lambda l, c, el, ec, t: {'range': {'start': {'line': l, 'character': c}, 'end': {'line': el, 'character': ec}}, 'newText': t}
    rg = lambda l, c, el, ec: '"range": {"end": {"character": %d, "line": %d}, "start": {"character": %d, "line": %d}}' % (ec, el, c, l)
    var, fun = 'Extract subexpression to variable', 'Extract to function'
    f = 'int f(int k)\n{\n\tint t = g(k + 1)  +  k;   // odd\n\tif (k) {\n\t\tfor (;;)\n\n\t\t\tt += k;\n\t}\n\treturn t;\n}\n'
    c = lambda cur, keys, edits, title=var, want=None, name='nn', **o: dict({'kind': 'pick', 'files': {'m.c': f}, 'cur': cur, 'keys': keys,
        'result': [{'title': title, 'command': 'x.apply', 'arguments': ['ROOT/m.c', 0]}], 'name': name, 'want': (want or f)[:-1],
        'cmdedit': {'changes': {'ROOT/m.c': edits}}}, **o)
    ev = [e(2, 1, 2, 1, 'auto placeholder = k + 1; '), e(2, 11, 2, 16, 'placeholder')]
    ef = [e(0, 0, 0, 0, 'void extracted(int &k, int &t) {\nfor (;;)\n\n\t\t\tt += k;\n}\n'), e(4, 2, 6, 10, 'extracted(k, t);')]
    dg = [{'range': {'start': {'line': 2, 'character': 1}, 'end': {'line': 2, 'character': 4}}, 'severity': 2, 'message': 'far'}]
    gv = f.replace('\tint t = g(k + 1)', '\tauto nn = k + 1;\n\tint t = g(nn)')
    nf = 'void nn(int &k, int &t) {\n\tfor (;;)\n\n\t\tt += k;\n}\n'
    use = lambda s, w='nn(k, t);': s.replace('for (;;)\n\n\t\t\tt += k;', w)
    f2 = f.replace('int k)', 'int k, S s = {},\n      int j = 0)')
    fs = 'struct S {\n' + ''.join('\t' * (l != '\n') + l for l in f.splitlines(True)) + '};\n'
    hd = dict(files={'m.c': f, 'm.h': 'struct S {\n\tint f(int k);\n};\n'},
              cmdedit={'changes': {'ROOT/m.c': ef, 'ROOT/m.h': [e(1, 1, 1, 1, 'void extracted(int &k, int &t);\n')]}})
    head = 'struct S {\n\tvoid nn(int &k, int &t);\n\tint f(int k);\n};'
    clang = lambda s: s.replace('nn(', 'extracted(')
    return [
        c([2, 11], 'v4l', ev, want=gv, req=rg(2, 11, 2, 16)),
        c([2, 15], 'v4h', ev, want=gv, req=rg(2, 11, 2, 16)),
        # whole lines: to the last one's end, its break left out
        c([6, 0], 'V2k', ef, fun, 'void nn(int &k, int &t) {\n\tfor (;;)\n\n\t\tt += k;\n}\n' + f.replace('for (;;)\n\n\t\t\tt += k;', 'nn(k, t);'), req=rg(4, 0, 6, 10)),
        # a string that holds a line break keeps it all
        c([4, 2], 'v', [e(0, 0, 0, 0, 'void extracted() {\nputs(R"(a\n\t\t\tb)");\n}\n'), e(4, 2, 4, 3, 'extracted();')], fun,
          'void nn() {\n\tputs(R"(a\n\t\t\tb)");\n}\n' + f.replace('\t\tfor', '\t\tnn();or'), req=rg(4, 2, 4, 3)),
        # a block: at the cursor
        c([2, 11], '\x16j', [], 'Fix', name='', req=rg(3, 9, 3, 9)),
        # all of the line's diagnostics; without a selection those at the cursor
        c([2, 11], 'v4l', [], 'Fix', name='', req='"message": "far"', diags=dg),
        c([2, 11], '', [], 'Fix', name='', req='"diagnostics": []', diags=dg),
        # laid out by a .clang-format already, and an edit that is no extraction
        c([2, 11], 'v4l', [e(1, 1, 2, 1, '\n    auto placeholder = k + 1;\n    '), e(2, 11, 2, 16, 'placeholder')],
          want=f.replace('\n\tint t = g(k + 1)', '\n    auto nn = k + 1;\n    int t = g(nn)'), req=rg(2, 11, 2, 16)),
        c([2, 11], 'v4l', [e(2, 1, 2, 1, 'extracted(k); ')], 'Fix', f.replace('\tint t', '\textracted(k); int t'), name='', req=rg(2, 11, 2, 16)),
        # in the middle of a line: it stays there
        c([2, 11], 'v4l', [e(3, 9, 3, 9, 'auto placeholder = k; ')], want=f.replace('{\n\t\t', '{auto nn = k; \n\t\t'), req=rg(2, 11, 2, 16)),
        # a method: its declaration goes in the header, its name asked for
        c([4, 2], 'V2j', ef, fun, nf + use(f), 'nn\r', req=rg(4, 0, 6, 10), head=head, **hd),
        # the cursor is on the name again; no name of C++ goes to the server
        c([4, 2], 'V2j', ef, fun, nf + use(f, 'Xn(k, t);'), 'nn\rrX', req=rg(4, 0, 6, 10), head=head, **hd),
        c([4, 2], 'V2j', ef, fun, clang(nf + use(f)), 'n-n\r', req=rg(4, 0, 6, 10), head=clang(head), then=['', ''], after=clang(nf + use(f))[:-1], **hd),
        # the function it stands before: its parameters on two lines, a {} in them; in a struct
        c([5, 2], 'V2j', [ef[0], e(5, 2, 7, 10, ef[1]['newText'])], fun, nf + use(f2), req=rg(5, 0, 7, 10), files={'m.c': f2}),
        c([5, 3], 'V2j', [e(1, 1, 1, 1, ef[0]['newText'].replace('\t\tt +', '\t\t\tt +')), e(5, 3, 7, 11, ef[1]['newText'])], fun,
          'struct S {\n\tvoid nn(int &k, int &t) {\n\t\tfor (;;)\n\n\t\t\tt += k;\n\t}\n' + fs[11:].replace('for (;;)\n\n\t\t\t\tt += k;', 'nn(k, t);'),
          req=rg(5, 0, 7, 11), files={'m.c': fs}),
        # a string goes on past a line's end: it keeps it all
        c([4, 2], 'v', [e(0, 0, 0, 0, 'void extracted() {\nputs("a\\\n\t\t\tb");\n}\n'), e(4, 2, 4, 3, 'extracted();')], fun,
          'void nn() {\n\tputs("a\\\n\t\t\tb");\n}\n' + f.replace('\t\tfor', '\t\tnn();or'), req=rg(4, 2, 4, 3)),
        # a type with the same word in it
        c([6, 0], 'V2k', [e(0, 0, 0, 0, ef[0]['newText'].replace('void', 'extracted_t')), ef[1]], fun, nf.replace('void', 'extracted_t') + use(f), req=rg(4, 0, 6, 10)),
        # the name kept: a rename later is the server's
        c([6, 0], 'V2k', ef, fun, clang(nf + use(f)), '', req=rg(4, 0, 6, 10), then=[':Rename zz\r', ''],
          ren={'changes': {'ROOT/m.c': [e(0, 5, 0, 14, 'zz')]}}, after=(nf.replace('nn', 'zz') + clang(use(f)))[:-1]),
        # refused, then another edit with the word: no name to type
        c([2, 11], 'v4l', [], name='', req=rg(2, 11, 2, 16), cmderr='too hard', msg='-32001: too hard', then=[':Rename placeholder\r', 'rZ'],
          ren={'changes': {'ROOT/m.c': [e(2, 5, 2, 6, 'placeholder')]}}, after=f.replace('int t = g(k + 1', 'int placeholder = g(k + Z')[:-1]),
        # the server says why not
        c([2, 11], 'v4l', [], name='', req=rg(2, 11, 2, 16), cmderr='too hard', msg='-32001: too hard'),
    ]

def whole():
    """A rename is made in all its files or in none (Davy, 2026-12-23), where
    Neovim leaves out one: both files open, then the other one typed in
    (typed, 2: and the server told) or not modifiable (fixed) before the answer"""
    e = {'range': {'start': {'line': 0, 'character': 0}, 'end': {'line': 0, 'character': 1}}, 'newText': 'nn'}
    c = {'files': {'m.c': 'x;\n', 'o.c': 'x;\n'}, 'result': {'changes': {'ROOT/m.c': [e], 'ROOT/o.c': [e]}}}
    return [dict(c, want='nn;'), dict(c, typed=1, want='x;'), dict(c, typed=2, want='x;'), dict(c, fixed=1, want='x;')]

def run_nvim(cases):
    d = tempfile.mkdtemp()
    for c in cases:
        for n, t in c['files'].items():
            p = os.path.join(d, str(c['k']), n)
            os.makedirs(os.path.dirname(p), exist_ok=True)
            open(p, 'wb').write(t.encode())
    with open(d + '/in.jsonl', 'w') as f:
        for c in cases: f.write(json.dumps(c) + '\n')
    open(d + '/log', 'w').close()
    open(d + '/t.lua', 'w').write('local IN, OUT, ROOT, PY, LOG, client, caps = %r, %r, %r, %r, %r\n'
                                  % (d + '/in.jsonl', d + '/out.jsonl', d, os.path.abspath(__file__), d + '/log') + LUA)
    # on an 80 x 24 screen: without a UI the compositor never places a float
    # (nvim_win_get_position() is not where it shows)
    tm = lambda *a: subprocess.run(['tmux', '-L', 'locs%d' % os.getpid(), *a], cwd=d, capture_output=True)
    tm('new-session', '-d', '-x', '80', '-y', '24', '-c', d, 'nvim -u %s -c "set hidden nomore" -c "luafile %s/t.lua"'
       % (os.path.join(os.path.dirname(os.path.abspath(__file__)), 'test_core_markdown.lua'), d))
    for _ in range(6000):
        if tm('has-session').returncode: break
        time.sleep(0.1)
    tm('kill-server')
    return [json.loads(l) for l in open(d + '/out.jsonl')]

def u16(b, p):
    l, col = lc(b, p)
    s = b[p - col:p].decode()
    return {'line': l, 'character': sum(2 if ord(ch) > 0xFFFF else 1 for ch in s)}

def serve(path, log, nvim):
    cases = [json.loads(l) for l in open(path)]
    i, o = sys.stdin.buffer, sys.stdout.buffer
    def send(m):
        s = json.dumps(m).encode()
        o.write(b'Content-Length: %d\r\n\r\n' % len(s) + s)
        o.flush()
    def case(uri):
        u = uri.rsplit('/', 2)
        if u[-2] == 'sub%20dir': u = uri.rsplit('/', 3)[:-1]
        return cases[int(u[-2])], u[0] + '/' + u[1] + '/'
    ids, last_k = [], None                   # slow()'s completions asked, in its case
    ver, run, held, nc = {}, None, None, 0   # each file's version as last told; executeCommand running; a held completion
    last = None
    def place(x, root, c):
        """an answer with its ROOT/ and the versions it names as now; for
        Neovim a late case's edits name a version as the core's do (it
        refuses unversioned ones and ones at the version it opened at:
        DESIGN.md's row)"""
        x = json.loads(json.dumps(x).replace('ROOT/', root))
        for e in [x] if isinstance(x, dict) else [a['edit'] for a in x or [] if isinstance(a, dict) and isinstance(a.get('edit'), dict)]:
            if nvim and c.get('late') and 'changes' in e:
                e['documentChanges'] = [{'textDocument': {'uri': u, 'version': 'CUR'}, 'edits': es} for u, es in e.pop('changes').items()]
            for d in e.get('documentChanges') or []:   # CUR: the version now; OLD: the one before
                v, t = ver.get(d['textDocument']['uri']), d['textDocument']['version']
                if t in ('CUR', 'OLD'): d['textDocument']['version'] = v if t == 'CUR' or v is None else max(v - 1, 0)
                # Neovim opens at version 0, which it never checks; the core at 1
                if nvim and c.get('late') and d['textDocument']['version'] == 0: d['textDocument']['version'] = 1
        return x
    while True:
        n = 0
        while True:
            h = i.readline()
            if not h: return
            if h in (b'\r\n', b'\n'): break
            if h.lower().startswith(b'content-length:'): n = int(h.split(b':')[1])
        m = json.loads(i.read(n))
        p = m.get('params') or {}
        if m.get('method') == 'initialize':
            # what the client says it takes back: a Location for LocationLink
            t = p['capabilities'].get('textDocument', {})
            open(log + '.init', 'w').write(json.dumps({k: t.get(k, {}).get(v) for k, v in [('definition', 'linkSupport'),
                ('implementation', 'linkSupport'), ('typeDefinition', 'linkSupport'), ('documentSymbol', 'hierarchicalDocumentSymbolSupport')]},
                sort_keys=True) + '\n')
            caps = {k: True for k in ('workspaceSymbolProvider', 'definitionProvider', 'referencesProvider', 'implementationProvider', 'typeDefinitionProvider',
                                      'documentSymbolProvider', 'hoverProvider', 'renameProvider', 'codeActionProvider', 'callHierarchyProvider')}
            caps.update(textDocumentSync=2, signatureHelpProvider={'triggerCharacters': ['(', ',']}, executeCommandProvider={'commands': ['x.apply']},
                        completionProvider={'triggerCharacters': ['.', '"', '>']})
            send({'jsonrpc': '2.0', 'id': m['id'], 'result': {'capabilities': caps}})
        elif m.get('method') in ('textDocument/didOpen', 'textDocument/didChange'):
            td = p['textDocument']
            if m['method'] == 'textDocument/didOpen': last = case(td['uri'])   # workspace/symbol names no file
            ver[td['uri']] = td['version']
            c, _ = case(td['uri'])
            if m['method'] == 'textDocument/didChange': continue
            if c.get('diags') and c['kind'] in ('edit', 'pick'):
                send({'jsonrpc': '2.0', 'method': 'textDocument/publishDiagnostics', 'params': {
                    'uri': td['uri'], 'version': td['version'], 'diagnostics': c['diags']}})
            if c['kind'] in ('diag', 'dlist') and td['uri'][-4:] not in ('/c.c', '/d.c'):
                b = c['files']['m.c'].encode()
                send({'jsonrpc': '2.0', 'method': 'textDocument/publishDiagnostics', 'params': {
                    'uri': td['uri'], 'version': td['version'],
                    'diagnostics': [{k: v for k, v in {'range': {'start': u16(b, a), 'end': u16(b, z)}, 'severity': c.get('sev', [1] * len(c['diags']))[i],
                                     'message': c.get('msg', ['m'] * len(c['diags']))[i]}.items() if v is not None} for i, (a, z) in enumerate(c['diags'])]}})
        elif m.get('id') == 'apply' and 'method' not in m:   # the client's answer to applyEdit, then the command's
            with open(log, 'a') as f: f.write(json.dumps(['applyEdit answered', m.get('result')], sort_keys=True) + '\n')
            send({'jsonrpc': '2.0', 'id': run, 'result': None})
        elif m.get('method') == '$/cancelRequest':   # what the client cancels, apart (test_lsp_locs.c's SPC s s guards; PR 222's review, M27)
            with open(log + '.cancel', 'a') as f: f.write(json.dumps(p['id']) + '\n')
        elif m.get('method') == 'workspace/executeCommand':
            c, root = case(p['arguments'][0])
            with open(log, 'a') as f: f.write(json.dumps([m['method'], p], sort_keys=True).replace(root, 'ROOT/') + '\n')
            run = m['id']
            if 'cmderr' in c: send({'jsonrpc': '2.0', 'id': run, 'error': {'code': -32001, 'message': c['cmderr']}}); continue
            send({'jsonrpc': '2.0', 'id': 'apply', 'method': 'workspace/applyEdit', 'params': {'edit': place(c['cmdedit'], root, c)}})
        elif 'id' in m and 'method' in m:
            c, root = case((p.get('textDocument') or p.get('item') or p)['uri']) if 'query' not in p else last
            with open(log, 'a') as f: f.write(json.dumps([m['method'], p], sort_keys=True).replace(root, 'ROOT/') + '\n')
            # clangd's: the other file, a URI
            res = root + 'o.c' if m['method'] == 'textDocument/switchSourceHeader' else \
                place(c['prep'], root, c) if m['method'] == 'textDocument/prepareCallHierarchy' else \
                c['by_line'][p['position']['line']] if 'by_line' in c else \
                place(c.get('ren'), root, c) if c['kind'] == 'pick' and m['method'] == 'textDocument/rename' else \
                place(c.get('result'), root, c)
            # hold: the first completion answered after the nreq-th, with
            # hold's items (its request was cancelled: not taken)
            if c.get('hold') and m['method'] == 'textDocument/completion':
                nc += 1
                if nc == 1: held = m['id']; continue
            if 'events' in c:
                if m['method'] == 'textDocument/completion':
                    ids = ids + [m['id']] if last_k == c['k'] else [m['id']]
                    last_k = c['k']
                    for n, w, v, *ms in c['events']:
                        if n != len(ids): continue
                        time.sleep(ms[0] / 1000 if ms else 0)
                        if v == DIE: os._exit(0)
                        send({'jsonrpc': '2.0', 'id': ids[w - 1], **({'error': {'code': -32801, 'message': v}} if v == FAIL else {'result': v})})
                elif 'sig' in c: send({'jsonrpc': '2.0', 'id': m['id'], 'result': c['sig']})
                continue
            send({'jsonrpc': '2.0', 'id': m['id'], 'error': {'code': -32603, 'message': c['error']}} if 'error' in c and c.get('errat', m['method']) == m['method'] else
                 {'jsonrpc': '2.0', 'id': m['id'], 'result': res})
            if c.get('hold') and nc == c['nreq']: send({'jsonrpc': '2.0', 'id': held, 'result': c['hold']})

def edges(k):
    """A place the key cannot reach, rare at random: C-] past the file's end
    ("^name\\s*(" guessed, ignoring case as tag.c does, and n then finds the
    next (the guess is the last search pattern); nothing guessed, in
    another file whose first line is blank or indented, and in this one), in
    a file that is not there, and gri past the end of one whose first line
    is indented"""
    def at(f, line): return {'uri': 'ROOT/' + f, 'range': {'start': {'line': line, 'character': 0}, 'end': {'line': line, 'character': 0}}}
    e = [('<C-]>', 'x = bar(1);\n', [0, 5], 'x\nbar (int a)\n', at('o.c', 9)),
         ('<C-]>n', 'x = bar(1);\n', [0, 5], 'x\nbar (int a)\nbar(2)\n', at('o.c', 9)),
         ('<C-]>', 'x = bar(1);\n', [0, 5], 'x\nint BAR(void)\n', at('o.c', 9)),
         ('<C-]>', 'x = bar(1);\n', [0, 5], '  \nint y;\n', at('o.c', 9)),
         ('<C-]>', 'x = bar(1);\n', [0, 5], '\tint y;\nz\n', at('o.c', 9)),
         ('<C-]>', 'x\n = baz;\n', [1, 3], '', at('m.c', 9)),
         ('<C-]>', 'x = bar(1);\n', [0, 5], '', at(GONE, 0)),
         ('gri', 'x = bar(1);\n', [0, 5], '\t bar(\nx\n', at('o.c', 3))]
    method = {'<C-]>': 'textDocument/definition', '<C-]>n': 'textDocument/definition', 'gri': 'textDocument/implementation'}
    return [{'k': k + i, 'kind': 'loc', 'files': {'m.c': m, 'o.c': o}, 'method': method[key], 'result': res, 'key': key, 'cur': cur}
            for i, (key, m, cur, o, res) in enumerate(e)]

def main():
    a = sys.argv[1:]
    if a[0] == '--serve': return serve(a[1], a[2], len(a) > 3)
    n, seed = int(a[0]), int(a[1]) if len(a) > 1 and a[1][0] != '-' else 1
    r = random.Random(seed)
    cases = [gen_loc(r, k) if k % 2 else gen_diag(r, k) for k in range(n)]
    cases += edges(n)
    r = random.Random(seed + 1)
    cases += [gen_hover(r, k) for k in range(len(cases), len(cases) + n // 2)]
    # an unclosed fence (a block render-markdown skips), a paragraph
    # starting with inline ``` (no fence), K's answer after the cursor
    # moved, and after K again there (each answer for its own line: the
    # first, line 0's, is not shown at line 1), after another file opened
    # (the cursor where it was), K with an operator pending (beeps), and
    # split_lines()'s blank lines after an @param but before indented code
    h = lambda v, **o: dict({'kind': 'hover', 'files': {'m.c': 'int x;\nint y;\n'}, 'cur': [0, 4], 'result': {'contents': {'kind': 'markdown', 'value': v}}}, **o)
    cases += [dict(c, k=len(cases) + i) for i, c in enumerate([h('x\n```'), h('x\n```c'), h('```x``` y\nz'), h('x', move=[1, 4]),
        h('x', move=[1, 4], again=1, by_line=[{'contents': 'line 0'}, None]),
        h('x', cur=[0, 0], edit='o.c', files={'m.c': 'int x;\n', 'o.c': 'int z;\n'}), h('x', keys='dK'),
        h('d\n\n@param a x\n\n\nmore\n@return r\n\n    code\nz\n\n\nw')])]
    # signature help, renames and code actions (PR 205), each from its own
    # stream so the cases before stay as recorded
    r = random.Random(seed + 2)
    cases += [gen_sig(r, k) for k in range(len(cases), len(cases) + n // 2)]
    r = random.Random(seed + 3)
    cases += [gen_edit(r, k) for k in range(len(cases), len(cases) + n)]
    cases += [dict(c, k=len(cases) + i, kind='comp') for i, c in enumerate(comps())]
    r = random.Random(seed + 4)
    cases += [gen_dlist(r, k) for k in range(len(cases), len(cases) + n // 2)]
    r = random.Random(seed + 5)
    cases += [gen_calls(r, k) for k in range(len(cases), len(cases) + n // 2)]
    r = random.Random(seed + 6)
    cases += [gen_wsym(r, k) for k in range(len(cases), len(cases) + n // 10)]
    r = random.Random(seed + 7)
    cases += [gen_dlist2(r, k) for k in range(len(cases), len(cases) + n // 10)]
    out = run_nvim(cases)
    with open(a[a.index('--record') + 1], 'w') as f:
        for c, o in zip(cases, out):
            if c['kind'] == 'dlist': c['sev'], c['msg'] = [d.get('severity') for d in c['nd']], [d['message'] for d in c['nd']]
            c.pop('nd', None)
            c.update(o)
            f.write(json.dumps(c, ensure_ascii=False) + '\n')
        for i, c in enumerate([dict(c, kind='whole') for c in whole()] + [dict(c, kind='comp') for c in slow()] + picks()):
            f.write(json.dumps(dict(c, k=len(cases) + i), ensure_ascii=False) + '\n')

if __name__ == '__main__':
    main()
