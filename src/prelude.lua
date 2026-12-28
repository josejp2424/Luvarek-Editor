-- Copyright (C) 2026 Essora Project
-- SPDX-License-Identifier: GPL-3.0-or-later
--
-- This program is free software: you can redistribute it and/or modify
-- it under the terms of the GNU General Public License as published by
-- the Free Software Foundation, either version 3 of the License, or
-- (at your option) any later version.
--
-- This program is distributed in the hope that it will be useful,
-- but WITHOUT ANY WARRANTY; without even the implied warranty of
-- MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
-- GNU General Public License for more details.
--
-- You should have received a copy of the GNU General Public License
-- along with this program.  If not, see <https://www.gnu.org/licenses/>.

-- luvarek-editor (from essora-editor): Lua helpers loaded into the embedded Neovim.
-- The GUI talks to these through nvim_exec_lua; state goes back to the GUI
-- through rpcnotify (event "essora_state").
local api, fn = vim.api, vim.fn
local M = {}
_G.luvarek = M

-- Documents live in hidden buffers so tabs can switch freely.
vim.o.hidden = true
vim.opt.shortmess:append("I")
-- Native runtime syntax/filetype definitions, not a separate Qt lexer.
vim.cmd('filetype plugin indent on')
vim.cmd('syntax enable')
M.syntax_enabled = true
-- Essora's GUI dialog owns the external-change decision. Never silently
-- replace a buffer because a user's Neovim configuration enabled autoread.
vim.o.autoread = false

local function pristine(b)
  return api.nvim_buf_is_valid(b)
    and api.nvim_buf_get_name(b) == ''
    and not vim.bo[b].modified
    and vim.bo[b].buftype == ''
    and api.nvim_buf_line_count(b) == 1
    and (api.nvim_buf_get_lines(b, 0, 1, false)[1] or '') == ''
end

local function listed_buffers()
  local out = {}
  for _, b in ipairs(api.nvim_list_bufs()) do
    if api.nvim_buf_is_valid(b) and vim.bo[b].buflisted and vim.bo[b].buftype == '' then
      table.insert(out, b)
    end
  end
  return out
end

function M.state()
  local cur = api.nvim_get_current_buf()
  local bufs = listed_buffers()
  local empty = (#bufs <= 1) and (#bufs == 0 or pristine(bufs[1]))
  local list = {}
  for _, b in ipairs(bufs) do
    if not (pristine(b) and #bufs > 1 and b ~= cur) then
      table.insert(list, { b, api.nvim_buf_get_name(b), vim.bo[b].modified and 1 or 0 })
    end
  end
  pcall(vim.rpcnotify, 0, 'luvarek_state', cur, list, empty)
  if M.ensure_insert then vim.schedule(M.ensure_insert) end
end

local group = api.nvim_create_augroup('LuvarekEditor', { clear = true })
api.nvim_create_autocmd(
  { 'BufEnter', 'BufAdd', 'BufDelete', 'BufWipeout', 'BufFilePost',
    'BufModifiedSet', 'BufWritePost', 'BufReadPost', 'BufUnload' },
  { group = group, callback = function() vim.schedule(M.state) end })

-- Tell GUI which writes came from Essora itself (never prompt for those).
api.nvim_create_autocmd('BufWritePost', { group = group, callback = function(ev)
  pcall(vim.rpcnotify, 0, 'luvarek_saved', ev.buf, api.nvim_buf_get_name(ev.buf))
end })

-- documents -----------------------------------------------------------------

-- Selections never travel to another document, and Insert mode is entered
-- with a real key: "startinsert" from RPC would swallow the next one typed.
local function leave_selection()
  if fn.mode():match('^[vVsS\22\19]') then
    api.nvim_feedkeys(api.nvim_replace_termcodes('<C-\\><C-N>', true, false, true), 'nx', false)
  end
end

local function enter_insert()
  vim.schedule(function()
    if M.easy and fn.mode() == 'n' and vim.bo.buftype == '' and vim.bo.modifiable then
      api.nvim_feedkeys('i', 'n', false)
    end
  end)
end

function M.new()
  leave_selection()
  if not pristine(api.nvim_get_current_buf()) then vim.cmd('enew') end
  enter_insert()
  M.state()
end

function M.edit(path)
  leave_selection()
  local bufs = listed_buffers()
  if #bufs == 1 and pristine(bufs[1]) and api.nvim_get_current_buf() == bufs[1] then
    vim.cmd('edit ' .. fn.fnameescape(path))
  else
    vim.cmd('enew')
    vim.cmd('edit ' .. fn.fnameescape(path))
  end
  enter_insert()
  M.state()
end

-- The GUI user has explicitly chosen Reload. Keep the same buffer/tab and
-- restore its cursor/scroll position where possible; discard local edits only
-- after confirmation in the GUI dialog.
function M.reload_buf(b, require_clean)
  if not api.nvim_buf_is_valid(b) or api.nvim_buf_get_name(b) == '' then
    return 'Buffer was closed'
  end
  if require_clean and vim.bo[b].modified then
    M.state()
    return 'modified'
  end
  local ok, err = pcall(api.nvim_buf_call, b, function()
    local view = fn.winsaveview()
    vim.cmd('silent edit!')
    pcall(fn.winrestview, view)
  end)
  M.state()
  if M.ensure_insert then vim.schedule(M.ensure_insert) end
  return ok and 'ok' or tostring(err)
end

function M.save()
  local b = api.nvim_get_current_buf()
  if api.nvim_buf_get_name(b) == '' then return 'noname' end
  vim.cmd('silent write')
  return 'ok'
end

-- ":saveas" leaves the old name behind as a second (alternate) buffer: remove it
-- so the document keeps a single tab, like in Geany
local function drop_old_buffer(old)
  if old == '' then return end
  local ob = fn.bufnr(old)
  if ob > 0 and ob ~= api.nvim_get_current_buf() then pcall(vim.cmd, 'silent! bwipeout ' .. ob) end
end

function M.save_as(b, path)
  if not api.nvim_buf_is_valid(b) then return 'Buffer was closed' end
  local existing = fn.bufnr(path)
  if existing > 0 and existing ~= b and vim.bo[existing].buflisted then return 'File is already open' end
  M.switch(b)
  local old = api.nvim_buf_get_name(0)
  if old == path then return M.save_buf(b) end
  local ok, err = pcall(vim.cmd, 'silent saveas! ' .. fn.fnameescape(path))
  if ok then drop_old_buffer(old) end
  M.state()
  return ok and 'ok' or tostring(err)
end

function M.save_all()
  local saved, noname = 0, 0
  for _, b in ipairs(listed_buffers()) do
    if vim.bo[b].modified then
      if api.nvim_buf_get_name(b) == '' then
        noname = noname + 1
      else
        api.nvim_buf_call(b, function() vim.cmd('silent write') end)
        saved = saved + 1
      end
    end
  end
  return { saved, noname }
end

-- the GUI has already asked what to do with unsaved changes
function M.close(b)
  vim.cmd('bdelete! ' .. b)
  M.state()
end

-- documents with unsaved changes, in tab order: "number<TAB>path" per line
function M.modified()
  local out = {}
  for _, b in ipairs(listed_buffers()) do
    if vim.bo[b].modified then out[#out + 1] = b .. '\t' .. api.nvim_buf_get_name(b) end
  end
  return table.concat(out, '\n')
end

function M.modified_buffers()
  local out = {}
  for _, b in ipairs(listed_buffers()) do
    if vim.bo[b].modified then out[#out+1] = b end
  end
  return out
end

function M.is_modified(b)
  return api.nvim_buf_is_valid(b) and vim.bo[b].modified
end

-- 'ok', 'noname' (needs a file name) or the error message
function M.save_buf(b)
  if not api.nvim_buf_is_valid(b) then return 'ok' end
  if api.nvim_buf_get_name(b) == '' then return 'noname' end
  local ok, err = pcall(api.nvim_buf_call, b, function() vim.cmd('silent write') end)
  if ok then return 'ok' end
  return tostring(err)
end

function M.switch(b)
  if not api.nvim_buf_is_valid(b) then return end
  leave_selection()
  vim.cmd('buffer ' .. b)
  enter_insert()
end

-- easy mode ------------------------------------------------------------------
-- Neovim starts in Normal mode, where letters are commands. In easy mode the
-- editor behaves like a regular text editor: you type right away, Backspace
-- and Delete work, Shift+arrows and the mouse select text and typing replaces
-- the selection. Turning easy mode off gives the plain Vim behaviour back.

M.easy = false
local easy_group = api.nvim_create_augroup('LuvarekEasy', { clear = true })
local last_pos = nil

function M.ensure_insert()
  if M.easy and fn.mode() == 'n' and vim.bo.buftype == '' and vim.bo.modifiable then
    vim.cmd('startinsert')
  end
end

function M.set_easy(on)
  M.easy = on and true or false
  api.nvim_clear_autocmds({ group = easy_group })
  pcall(vim.keymap.del, 'i', '<Esc>')
  if M.easy then
    vim.o.selectmode = 'mouse,key'
    vim.o.keymodel = 'startsel,stopsel'
    vim.o.selection = 'exclusive'   -- Shift+Right x2 selects exactly 2 characters
    vim.o.whichwrap = 'b,s,<,>,[,]'
    vim.o.showmode = false
    -- Esc must not leave Insert mode (it only closes a completion popup)
    vim.keymap.set('i', '<Esc>', function()
      return fn.pumvisible() == 1 and '<C-e>' or ''
    end, { expr = true, replace_keycodes = true })
    api.nvim_create_autocmd('InsertLeavePre', { group = easy_group,
      callback = function() last_pos = api.nvim_win_get_cursor(0) end })
    api.nvim_create_autocmd('ModeChanged', { group = easy_group, pattern = '*:n',
      callback = function()
        local old = vim.v.event.old_mode
        vim.schedule(function()
          -- while a selection is being typed in (see select_range) do not jump back to Insert
          if M.feeding and vim.loop.now() - M.feeding < 250 then return end
          if M.easy and fn.mode() == 'n' and vim.bo.buftype == '' and vim.bo.modifiable then
            if old == 'i' and last_pos then pcall(api.nvim_win_set_cursor, 0, last_pos) end
            vim.cmd('startinsert')
          end
        end)
      end })
    api.nvim_create_autocmd({ 'BufEnter', 'WinEnter' }, { group = easy_group,
      callback = function() vim.schedule(M.ensure_insert) end })
    M.ensure_insert()
  else
    vim.o.selectmode = ''
    vim.o.keymodel = ''
    vim.o.selection = 'inclusive'
    vim.o.whichwrap = 'b,s'
    vim.o.showmode = true
    if fn.mode():match('^[iR]') then vim.cmd('stopinsert') end
  end
end

-- Horizontal mouse selection needs a one-past-EOL cursor in easy mode so
-- the last character is included (selection=exclusive). Normal cursor
-- wrapping must be disabled while the pointer remains outside the side edge.
-- Keep these settings strictly temporary; a vertical drag and keyboard edits
-- continue using the user's original Neovim options.
local horizontal_drag_options = nil

function M.begin_horizontal_drag()
  if horizontal_drag_options then return end
  local ww, ve = vim.o.whichwrap, vim.o.virtualedit
  horizontal_drag_options = { ww = ww, ve = ve }
  local parts = {}
  for part in ww:gmatch('[^,]+') do
    if part ~= '<' and part ~= '>' then parts[#parts + 1] = part end
  end
  vim.o.whichwrap = table.concat(parts, ',')
  local has_extra = false
  for part in ve:gmatch('[^,]+') do
    if part == 'all' or part == 'onemore' then has_extra = true end
  end
  if not has_extra then
    vim.o.virtualedit = (ve == '' and 'onemore' or ve .. ',onemore')
  end
end

-- Move the end of the selection n characters (n < 0: left) in ONE step.
-- Sending n <S-Right> keys costs O(column) per key on a very long line (about
-- 0.5 ms per key at column 290000), which froze Neovim during auto-scroll.
function M.extend_sel(n)
  local lnum, bcol = unpack(api.nvim_win_get_cursor(0))
  local line = api.nvim_get_current_line()
  local len = #line
  local ci = fn.charidx(line, bcol)
  if ci < 0 then ci = fn.strchars(line) end
  local nchars = fn.charidx(line, len)
  if nchars < 0 then nchars = fn.strchars(line) end
  local maxc = nchars
  local ve = vim.o.virtualedit
  if not (ve:find('onemore', 1, true) or ve:find('all', 1, true)) then
    maxc = math.max(nchars - 1, 0)
  end
  local target = math.max(0, math.min(ci + n, maxc))
  local nb = fn.byteidx(line, target)
  if nb < 0 then nb = len end
  api.nvim_win_set_cursor(0, { lnum, nb })
end

function M.end_horizontal_drag()
  if not horizontal_drag_options then return end
  local saved = horizontal_drag_options
  horizontal_drag_options = nil
  vim.o.whichwrap = saved.ww
  vim.o.virtualedit = saved.ve
end

-- clipboard helpers ---------------------------------------------------------

-- Select mode (what Shift+arrows and the mouse start in easy mode) -> Visual
local function to_visual()
  local m = fn.mode()
  if m:match('^[sS\19]') then vim.cmd('normal! \7') end
  return fn.mode()
end

function M.copy(cut)
  local m = to_visual()
  if not m:match('^[vV\22]') then return vim.NIL end
  vim.cmd('normal! "z' .. (cut and 'd' or 'y'))
  return fn.getreg('z')
end

function M.selection()
  local m = to_visual()
  if m:match('^[vV\22]') then
    vim.cmd('normal! "zy')
    return fn.getreg('z')
  end
  return fn.expand('<cword>')
end

-- search and replace ----------------------------------------------------------
-- Same options as Geany's Find / Replace dialogs. The GUI passes a bit mask.

local bit = require('bit')
local F = { CASE = 1, WORD = 2, WSTART = 4, REGEX = 8, ESC = 32, BACK = 64 }
local NL = '\238\128\128'   -- private-use marker for a newline typed as "\n"

local function flag(fl, f) return bit.band(fl, f) ~= 0 end

-- \\ \t \n \r \uXXXX  ->  the real characters
local function unescape(s)
  local out, i = {}, 1
  while i <= #s do
    local c = s:sub(i, i)
    if c == '\\' and i < #s then
      local n = s:sub(i + 1, i + 1)
      if n == '\\' then out[#out + 1] = '\\'; i = i + 2
      elseif n == 't' then out[#out + 1] = '\t'; i = i + 2
      elseif n == 'r' then out[#out + 1] = '\r'; i = i + 2
      elseif n == 'n' then out[#out + 1] = NL; i = i + 2
      elseif n == 'u' and s:sub(i + 2, i + 5):match('^%x%x%x%x$') then
        out[#out + 1] = fn.nr2char(tonumber(s:sub(i + 2, i + 5), 16)); i = i + 6
      else out[#out + 1] = c; i = i + 1 end
    else
      out[#out + 1] = c; i = i + 1
    end
  end
  return table.concat(out)
end

-- Perl-like regular expression -> Vim "very magic" syntax
local function conv_regex(t)
  local out, i = {}, 1
  while i <= #t do
    local c = t:sub(i, i)
    local n = t:sub(i + 1, i + 1)
    if c == '\\' and i < #t then
      if n == 'b' then out[#out + 1] = '%(<|>)' else out[#out + 1] = c .. n end
      i = i + 2
    elseif c == '(' and t:sub(i + 1, i + 2) == '?:' then
      out[#out + 1] = '%('; i = i + 3
    elseif (c == '*' or c == '+') and n == '?' then
      out[#out + 1] = (c == '*') and '{-}' or '{-1,}'; i = i + 2
    else
      out[#out + 1] = c; i = i + 1
    end
  end
  return table.concat(out)
end

local function mkpat(t, fl)
  local p
  if flag(fl, F.REGEX) then
    p = conv_regex(t)
    if flag(fl, F.WORD) then p = '<%(' .. p .. ')>'
    elseif flag(fl, F.WSTART) then p = '<' .. p end
    p = '\\v' .. p
  else
    if flag(fl, F.ESC) then t = unescape(t) end
    local e = fn.escape(t, '\\')
    if flag(fl, F.WORD) then e = '\\<' .. e .. '\\>'
    elseif flag(fl, F.WSTART) then e = '\\<' .. e end
    p = '\\V' .. e
  end
  return (flag(fl, F.CASE) and '\\C' or '\\c') .. p
end

local function mkrepl(r, fl)
  if flag(fl, F.REGEX) then
    local out, i = {}, 1
    while i <= #r do
      local c, n = r:sub(i, i), r:sub(i + 1, i + 1)
      if c == '\\' and n:match('%d') then out[#out + 1] = c .. n; i = i + 2
      elseif c == '\\' and n == 't' then out[#out + 1] = '\t'; i = i + 2
      elseif c == '\\' and n == 'n' then out[#out + 1] = NL; i = i + 2
      elseif c == '\\' and n == '\\' then out[#out + 1] = '\\\\'; i = i + 2
      elseif c == '&' or c == '~' then out[#out + 1] = '\\' .. c; i = i + 1
      else out[#out + 1] = c; i = i + 1 end
    end
    return table.concat(out)
  end
  if flag(fl, F.ESC) then r = unescape(r) end
  return (r:gsub('[\\&~]', '\\%0'))
end

local function split_nl(s)
  return vim.split((s:gsub(NL, '\n')), '\n', { plain = true })
end

local function buf_line(buf, l)
  return api.nvim_buf_get_lines(buf, l - 1, l, false)[1] or ''
end

-- current charwise selection: l1, c1 (0-based byte), l2, c2 (end, exclusive)
local function cur_sel()
  local m = fn.mode()
  if m ~= 'v' and m ~= 's' then return nil end
  local a, b = fn.getpos('v'), fn.getpos('.')
  local p1, p2 = { a[2], a[3] - 1 }, { b[2], b[3] - 1 }
  if p1[1] > p2[1] or (p1[1] == p2[1] and p1[2] > p2[2]) then p1, p2 = p2, p1 end
  local line2 = buf_line(0, p2[1])
  if vim.o.selection ~= 'exclusive' then
    p2[2] = fn.byteidx(line2, fn.charidx(line2, p2[2]) + 1)
    if p2[2] < 0 then p2[2] = #line2 end
  end
  p1[2] = math.min(p1[2], #buf_line(0, p1[1]))
  p2[2] = math.min(p2[2], #line2)
  return p1[1], p1[2], p2[1], p2[2]
end
M.sel = cur_sel

-- Selecting is done with typed keys (not :normal inside this call): that way
-- Neovim's own Select-mode state machine runs and typing replaces the match.
local function select_range(sl, sc, el, ec)
  local m = fn.mode()
  api.nvim_win_set_cursor(0, { sl, sc })
  if sl ~= el then return end                    -- multi-line: only position the cursor
  local text = buf_line(0, sl):sub(sc + 1, ec)
  local n = fn.strchars(text)
  if n == 0 then return end
  local moves = (vim.o.selection == 'exclusive') and n or (n - 1)
  local keys
  if m == 'i' then keys = '<C-\\><C-O>v'
  elseif m:match('^[vVsS\22\19]') then keys = '<C-\\><C-N>v'   -- Esc would return to Insert (selection started from it)
  else keys = 'v' end
  keys = keys .. string.rep('l', moves)
  if M.easy then keys = keys .. '<C-g>' end
  M.feeding = vim.loop.now()
  vim.defer_fn(function() if M.ensure_insert then M.ensure_insert() end end, 300)
  api.nvim_feedkeys(api.nvim_replace_termcodes(keys, true, false, true), 'nt', false)
end

-- every match start/end in one line, from byte `from`
local function line_matches(line, p, from, upto)
  local res, start = {}, from
  while start <= #line do
    local m = fn.matchstrpos(line, p, start)
    if m[2] < 0 or (upto and m[2] >= upto) then break end
    res[#res + 1] = { m[2], m[3] }
    start = (m[3] > m[2]) and m[3] or (m[2] + 1)
  end
  return res
end

-- next match from (l, c): forward = first start >= c, backward = last start < c
local function find_pos(p, fwd, l, c)
  local n = api.nvim_buf_line_count(0)
  if fwd then
    for k = 0, n do
      local ln = ((l - 1 + k) % n) + 1
      local line = buf_line(0, ln)
      local ms = line_matches(line, p, (k == 0) and c or 0, nil)
      if k == n then ms = line_matches(line, p, 0, c) end     -- wrapped back to the start line
      if ms[1] then return ln, ms[1][1], ms[1][2] end
    end
  else
    for k = 0, n do
      local ln = ((l - 1 - k) % n) + 1
      local line = buf_line(0, ln)
      local ms = line_matches(line, p, 0, (k == 0) and c or nil)
      if k == n then ms = line_matches(line, p, c, nil) end
      if ms[#ms] then return ln, ms[#ms][1], ms[#ms][2] end
    end
  end
  return nil
end

local function find_next(p, fwd, inc)
  local l1, c1, l2, c2 = cur_sel()
  local l, c
  if l1 then
    if fwd and not inc then l, c = l2, c2 else l, c = l1, c1 end
  else
    local pos = api.nvim_win_get_cursor(0)
    l, c = pos[1], pos[2]
  end
  local ml, m0, m1 = find_pos(p, fwd, l, c)
  if not ml then return false end
  select_range(ml, m0, ml, m1)
  return true
end

-- Find (select the next/previous match). inc = incremental (quick search).
function M.find(t, fl, fwd, inc)
  if t == '' then
    vim.cmd('nohlsearch')
    return true
  end
  local ok, res = pcall(function()
    local p = mkpat(t, fl)
    fn.setreg('/', p)
    vim.o.hlsearch = false
    return find_next(p, fwd, inc)
  end)
  if not ok then return vim.NIL end      -- invalid regular expression
  return res
end

-- Geany's "Replace" / "Replace & Find": replaces the selected match; with
-- nothing selected it just finds the next one.
function M.replace(t, r, fl, and_find)
  if t == '' then return { 0, 0 } end
  local ok, res = pcall(function()
    local p, rr = mkpat(t, fl), mkrepl(r, fl)
    local fwd = not flag(fl, F.BACK)
    local l1, c1, l2, c2 = cur_sel()
    if not vim.bo.modifiable or vim.bo.readonly then return { -1, 0 } end
    if not l1 then
      return { 0, find_next(p, fwd, false) and 1 or 0 }
    end
    local line = buf_line(0, l1)
    local m = fn.matchstrpos(line, p, c1)
    if l1 ~= l2 or m[2] ~= c1 or m[3] ~= c2 then
      return { 0, find_next(p, fwd, false) and 1 or 0 }
    end
    local lines = split_nl(fn.substitute(m[1], p, rr, ''))
    api.nvim_buf_set_text(0, l1 - 1, c1, l1 - 1, m[3], lines)
    local el = l1 + #lines - 1
    local ec = (#lines == 1) and (c1 + #lines[1]) or #lines[#lines]
    local found = 0
    if and_find then
      local ml, m0, m1
      if fwd then ml, m0, m1 = find_pos(p, true, el, ec) else ml, m0, m1 = find_pos(p, false, l1, c1) end
      if ml then
        select_range(ml, m0, ml, m1)
        found = 1
      end
    end
    if found == 0 then select_range(l1, c1, el, ec) end
    return { 1, found }
  end)
  if not ok then return { -1, 0 } end
  return res
end

local function replace_range(buf, p, rr, first, last, c1, c2)
  local total = 0
  local lines = api.nvim_buf_get_lines(buf, first, last + 1, false)
  local out = {}
  for i, s in ipairs(lines) do
    local li = first + i - 1
    local a, b = 0, #s
    if c1 and li == first then a = c1 end
    if c2 and li == last then b = math.min(c2, #s) end
    local mid = s:sub(a + 1, b)
    local n = #line_matches(mid, p, 0, nil)
    if n > 0 then
      local new = s:sub(1, a) .. fn.substitute(mid, p, rr, 'g') .. s:sub(b + 1)
      for _, piece in ipairs(split_nl(new)) do out[#out + 1] = piece end
      total = total + n
    else
      out[#out + 1] = s
    end
  end
  if total > 0 then api.nvim_buf_set_lines(buf, first, last + 1, false, out) end
  return total
end

-- scope: 'doc' | 'sel' | 'session'; returns { replaced, documents } or { -1, 0 }
function M.replace_all(t, r, fl, scope)
  if t == '' then return { -1, 0 } end
  local ok, total, docs, skipped = pcall(function()
    local p, rr = mkpat(t, fl), mkrepl(r, fl)
    fn.matchstrpos('', p, 0)
    if scope == 'sel' then
      if not vim.bo.modifiable or vim.bo.readonly then return -1, 0 end
      local l1, c1, l2, c2 = cur_sel()
      if not l1 then
        local mode = fn.mode()
        if mode == 'V' or mode == 'S' then
          l1, l2 = fn.line('v'), fn.line('.')
          if l1 > l2 then l1, l2 = l2, l1 end
        else
          return 0, 0 -- never replace an old, no-longer-selected range
        end
      end
      local n = replace_range(0, p, rr, l1 - 1, l2 - 1, c1, c2)
      return n, (n > 0) and 1 or 0
    elseif scope == 'session' then
      local tot, nd, skipped = 0, 0, 0
      for _, b in ipairs(listed_buffers()) do
        local loaded = api.nvim_buf_is_loaded(b) or pcall(fn.bufload, b)
        if loaded and api.nvim_buf_is_loaded(b) and vim.bo[b].modifiable and not vim.bo[b].readonly then
          local replaced,n = pcall(replace_range,b,p,rr,0,api.nvim_buf_line_count(b)-1)
          if replaced then
            tot = tot + n
            if n > 0 then nd = nd + 1 end
          else
            skipped = skipped + 1
          end
        else
          skipped = skipped + 1
        end
      end
      return tot, nd, skipped
    end
    if not vim.bo.modifiable or vim.bo.readonly then return -1, 0 end
    local n = replace_range(0, p, rr, 0, api.nvim_buf_line_count(0) - 1)
    return n, (n > 0) and 1 or 0
  end)
  if not ok then return { -1, 0 } end
  return { total, docs, skipped or 0 }
end

-- Geany's "Mark": highlight every match in the document
M.mark_ids = {}
function M.unmark()
  for _, id in ipairs(M.mark_ids) do pcall(fn.matchdelete, id) end
  M.mark_ids = {}
end

function M.mark(t, fl)
  M.unmark()
  if t == '' then return 0 end
  local ok, n = pcall(function()
    local p = mkpat(t, fl)
    local count = 0
    for l = 1, api.nvim_buf_line_count(0) do
      count = count + #line_matches(buf_line(0, l), p, 0, nil)
    end
    M.mark_ids[#M.mark_ids + 1] = fn.matchadd('Search', p, 10)
    return count
  end)
  return ok and n or -1
end

-- Geany's "Find All": list of { buffer, name, line, col, text }
function M.find_all(t, fl, scope)
  if t == '' then return {} end
  local ok, res = pcall(function()
    local p = mkpat(t, fl)
    local out = {}
    local bufs = (scope == 'session') and listed_buffers() or { api.nvim_get_current_buf() }
    for _, b in ipairs(bufs) do
      local name = api.nvim_buf_get_name(b)
      if not api.nvim_buf_is_loaded(b) then pcall(fn.bufload,b) end
      local lines = api.nvim_buf_is_loaded(b) and api.nvim_buf_get_lines(b, 0, -1, false) or {}
      for l, line in ipairs(lines) do
        local ms = line_matches(line, p, 0, nil)
        if ms[1] then out[#out + 1] = { b, name, l, ms[1][1] + 1, line } end
        if #out >= 5000 then return out end
      end
    end
    return out
  end)
  return ok and res or vim.NIL
end

function M.goto_pos(buf, lnum, col)
  if api.nvim_buf_is_valid(buf) and buf ~= api.nvim_get_current_buf() then vim.cmd('buffer ' .. buf) end
  local m = fn.mode()
  if m:match('^[vVsS\22\19]') then vim.cmd('normal! \27') end
  api.nvim_win_set_cursor(0, { math.max(1, math.min(lnum, api.nvim_buf_line_count(0))), math.max(0, col - 1) })
  vim.cmd('normal! zz')
  if M.ensure_insert then vim.schedule(M.ensure_insert) end
end

function M.goto_line(n)
  M.goto_pos(api.nvim_get_current_buf(), n, 0)
end

-- context menu, clipboard and file helpers ------------------------------------

function M.ctx()
  local ut = fn.undotree()
  return {
    ut.seq_cur > 0 and 1 or 0,
    ut.seq_cur < ut.seq_last and 1 or 0,
    fn.mode():match('^[vVsS\22\19]') and 1 or 0,
    (vim.bo.modifiable and not vim.bo.readonly) and 1 or 0,
    api.nvim_buf_get_name(0) ~= '' and 1 or 0,
  }
end

-- selected text without changing anything (the selection stays)
function M.sel_text()
  local l1, c1, l2, c2 = cur_sel()
  if l1 then
    return table.concat(api.nvim_buf_get_text(0, l1 - 1, c1, l2 - 1, c2, {}), '\n')
  end
  local m = fn.mode()
  if m == 'V' or m == 'S' then
    local a, b = fn.line('v'), fn.line('.')
    if a > b then a, b = b, a end
    return table.concat(api.nvim_buf_get_lines(0, a - 1, b, false), '\n') .. '\n'
  end
  return vim.NIL
end

function M.all_text()
  return table.concat(api.nvim_buf_get_lines(0, 0, -1, false), '\n') .. '\n'
end

-- rename the file of the current document
function M.rename(new)
  local old = api.nvim_buf_get_name(0)
  if old == '' then return 'Document has no file name' end
  if old == new then return 'ok' end
  if vim.loop.fs_lstat(new) or fn.bufnr(new) > 0 then return 'Destination already exists' end
  -- Never forcibly overwrite the destination and never delete the old file
  -- until Neovim has successfully saved the new one.
  local ok, err = pcall(vim.cmd, 'silent saveas ' .. fn.fnameescape(new))
  if not ok then return tostring(err) end
  drop_old_buffer(old)
  if vim.loop.fs_lstat(old) and fn.delete(old) ~= 0 then
    M.state()
    return 'New file saved, but the original could not be removed'
  end
  M.state()
  return 'ok'
end

-- colours taken from the GUI theme ---------------------------------------------

local function mix(a, b, t)          -- t = share of b
  local function m(sh)
    local x, y = bit.band(bit.rshift(a, sh), 255), bit.band(bit.rshift(b, sh), 255)
    return math.floor(x * (1 - t) + y * t + 0.5)
  end
  return bit.lshift(m(16), 16) + bit.lshift(m(8), 8) + m(0)
end

function M.set_syntax(on)
  M.syntax_enabled = on and true or false
  if M.syntax_enabled then
    vim.cmd('syntax enable')
    -- Runtime filetype detection also handles shebangs, when available.
    for _, b in ipairs(listed_buffers()) do
      if api.nvim_buf_is_loaded(b) then
        if vim.bo[b].filetype == '' and api.nvim_buf_get_name(b) ~= '' then
          local ok, ft = pcall(vim.filetype.match, {buf=b})
          if ok and ft then vim.bo[b].filetype = ft end
        end
        if vim.bo[b].filetype ~= '' then vim.bo[b].syntax = vim.bo[b].filetype end
      end
    end
  else
    vim.cmd('syntax off')
  end
  if M.theme then
    local t = M.theme
    M.set_theme(t.bg,t.fg,t.sbg,t.sfg,t.dark)
  end
end

function M.set_filetype(ft)
  if ft == 'auto' then
    local ok, detected = pcall(vim.filetype.match, {buf=api.nvim_get_current_buf()})
    ft = ok and detected or ''
  end
  if ft ~= '' and not ft:match('^[a-zA-Z0-9_]+$') then return false end
  vim.bo.filetype = ft
  if M.syntax_enabled then vim.bo.syntax = ft else vim.bo.syntax = '' end
  if M.pos then M.pos() end
  return true
end

-- Default syntax colours adapt to the editor's base; preserve explicitly
-- configured Neovim colourschemes. All token classification stays in Neovim.
local function syntax_colors(t, hl)
  local name = vim.g.colors_name
  if name and name ~= 'default' and name ~= 'vim' then return end
  local dark = t.dark
  local colors = {
    Comment = {0x96a3ad, 0x58656c}, Constant = {0xe2ae78, 0x8d4500},
    String = {0xb4d58c, 0x356425}, Character = {0xb4d58c, 0x356425},
    Number = {0xe2ae78, 0x8d4500}, Boolean = {0xd1a5e8, 0x794290},
    Float = {0xe2ae78, 0x8d4500}, Identifier = {0x94c7e8, 0x225d83},
    Function = {0x94c7e8, 0x225d83}, Statement = {0xc9a5e4, 0x6f4191},
    Conditional = {0xc9a5e4, 0x6f4191}, Repeat = {0xc9a5e4, 0x6f4191},
    Keyword = {0xc9a5e4, 0x6f4191}, Type = {0x78c9be, 0x10665e},
    PreProc = {0xe6bc78, 0x875a16}, Include = {0xe6bc78, 0x875a16},
    Define = {0xe6bc78, 0x875a16}, Special = {0xe0a391, 0x914531},
    Title = {0xa7c66d, 0x486d17},
  }
  local function lum(c)
    local function channel(n)
      n = n / 255
      return n <= 0.04045 and n / 12.92 or ((n + 0.055)/1.055)^2.4
    end
    return .2126*channel(bit.band(bit.rshift(c,16),255)) +
      .7152*channel(bit.band(bit.rshift(c,8),255)) + .0722*channel(bit.band(c,255))
  end
  local lb = lum(t.bg)
  for key, pair in pairs(colors) do
    local c = dark and pair[1] or pair[2]
    local function contrast(a)
      local l = lum(a)
      return (math.max(l,lb)+.05)/(math.min(l,lb)+.05)
    end
    -- Pull low-contrast tokens toward the theme's normal text colour.
    for _ = 1, 6 do
      if contrast(c) >= 4.5 then break end
      c = mix(c,t.fg,.25)
    end
    hl(key,{fg=c, italic=(key=='Comment'), bold=(key=='Title')})
  end
end

local function apply_theme()
  local t = M.theme
  if not t then return end
  local hl = function(name, def) api.nvim_set_hl(0, name, def) end
  local line = mix(t.bg, t.fg, 0.07)
  hl('Normal', { fg = t.fg, bg = t.bg })
  hl('NormalNC', { fg = t.fg, bg = t.bg })
  hl('NormalFloat', { fg = t.fg, bg = mix(t.bg, t.fg, 0.06) })
  hl('MsgArea', { fg = t.fg, bg = t.bg })
  hl('Visual', { fg = t.sfg, bg = t.sbg })
  hl('VisualNOS', { fg = t.sfg, bg = t.sbg })
  hl('CursorLine', { bg = line })
  hl('CursorColumn', { bg = line })
  hl('ColorColumn', { bg = line })
  hl('LineNr', { fg = mix(t.fg, t.bg, 0.55), bg = t.bg })
  hl('CursorLineNr', { fg = t.fg, bg = line, bold = true })
  hl('SignColumn', { bg = t.bg })
  hl('FoldColumn', { fg = mix(t.fg, t.bg, 0.55), bg = t.bg })
  hl('Folded', { fg = mix(t.fg, t.bg, 0.3), bg = mix(t.bg, t.fg, 0.08) })
  hl('EndOfBuffer', { fg = t.bg, bg = t.bg })
  hl('NonText', { fg = mix(t.fg, t.bg, 0.65) })
  hl('Whitespace', { fg = mix(t.fg, t.bg, 0.65) })
  hl('WinSeparator', { fg = mix(t.fg, t.bg, 0.7) })
  hl('Search', { fg = t.fg, bg = mix(t.sbg, t.bg, 0.4) })
  hl('IncSearch', { fg = t.sfg, bg = t.sbg })
  hl('MatchParen', { bg = mix(t.bg, t.fg, 0.25), bold = true })
  hl('Cursor', { fg = t.bg, bg = t.fg })
  hl('lCursor', { fg = t.bg, bg = t.fg })
  hl('CursorIM', { fg = t.bg, bg = t.fg })
  hl('Pmenu', { fg = t.fg, bg = mix(t.bg, t.fg, 0.08) })
  hl('PmenuSel', { fg = t.sfg, bg = t.sbg })
  syntax_colors(t, hl)
end

function M.set_theme(bg, fg, sbg, sfg, dark)
  M.theme = { bg = bg, fg = fg, sbg = sbg, sfg = sfg, dark = dark }
  local background = dark and 'dark' or 'light'
  if vim.o.background ~= background then vim.o.background = background end
  apply_theme()
end

api.nvim_create_autocmd({ 'ColorScheme', 'OptionSet' }, { group = group, pattern = { '*', 'background' },
  callback = function() vim.schedule(apply_theme) end })

-- status information and view options ---------------------------------------

local pos_pending = false
local maxw_cache = { buf = -1, tick = -1, w = 0, t = 0 }

-- display width of the widest line (only needed for the horizontal scroll bar)
local function widest_line(b)
  local tick = api.nvim_buf_get_changedtick(b)
  local now = vim.loop.now()
  local c = maxw_cache
  if c.buf == b and (c.tick == tick or now - c.t < 1000) then return c.w end
  local w = 0
  if api.nvim_buf_line_count(b) <= 100000 then
    for _, line in ipairs(api.nvim_buf_get_lines(b, 0, -1, false)) do
      local dw = fn.strdisplaywidth(line)
      if dw > w then w = dw end
    end
  end
  maxw_cache = { buf = b, tick = tick, w = w, t = now }
  return w
end

-- display width of the cursor line, cached so that moving along a very long
-- line does not measure it again on every cursor movement
local curw_cache = { buf = -1, lnum = -1, tick = -1, w = 0 }
local function cursor_line_width(b)
  local lnum = api.nvim_win_get_cursor(0)[1]
  local tick = api.nvim_buf_get_changedtick(b)
  local c = curw_cache
  if c.buf == b and c.lnum == lnum and c.tick == tick then return c.w end
  local w = fn.strdisplaywidth(fn.getline('.'))
  curw_cache = { buf = b, lnum = lnum, tick = tick, w = w }
  return w
end

function M.pos()
  pos_pending = false
  local b = api.nvim_get_current_buf()
  local sel = 0
  if fn.mode():match('^[vVsS\22\19]') then sel = fn.wordcount().visual_chars or 0 end
  local enc = vim.bo.fileencoding ~= '' and vim.bo.fileencoding or vim.o.encoding
  local info = fn.getwininfo(api.nvim_get_current_win())[1]
  local maxw = vim.o.wrap and 0 or math.max(widest_line(b), cursor_line_width(b))
  pcall(vim.rpcnotify, 0, 'luvarek_pos', api.nvim_win_get_cursor(0)[1],
    api.nvim_buf_line_count(b), fn.virtcol('.') - 1, sel,
    vim.bo.readonly and 1 or 0, vim.bo.modified and 1 or 0, vim.bo.fileformat, enc,
    vim.bo.filetype, vim.bo.expandtab and 1 or 0,
    fn.line('w0'), fn.line('w$'), fn.winsaveview().leftcol, maxw,
    info.width - info.textoff, vim.o.wrap and 1 or 0, fn.mode())
end

local function queue_pos()
  if pos_pending then return end
  pos_pending = true
  vim.defer_fn(M.pos, 15)
end
api.nvim_create_autocmd(
  { 'CursorMoved', 'CursorMovedI', 'ModeChanged', 'TextChanged', 'TextChangedI', 'FileType',
    'BufEnter', 'BufModifiedSet', 'BufWritePost', 'WinScrolled', 'WinResized' },
  { group = group, callback = queue_pos })

-- The GUI has its own status bar; line numbers like in Geany.
vim.o.laststatus = 0
vim.o.ruler = false
vim.o.showcmd = false
vim.o.number = true
vim.o.cursorline = true
vim.o.signcolumn = 'no'
vim.opt.fillchars:append({ eob = ' ' })

-- scroll bars: move the view and keep the cursor inside it (one atomic restview,
-- otherwise Neovim scrolls back to show the cursor)
function M.scroll_to(top)
  local total = api.nvim_buf_line_count(0)
  top = math.max(1, math.min(top, total))
  local h = math.max(1, fn.winheight(0))
  local so = math.min(vim.o.scrolloff, math.floor((h - 1) / 2))
  local lo = (top == 1) and 1 or (top + so)
  local hi = math.min(total, top + h - 1)
  if hi < total then hi = hi - so end
  if hi < lo then hi = lo end
  local cur = api.nvim_win_get_cursor(0)
  local l = math.max(lo, math.min(cur[1], hi))
  fn.winrestview({ topline = top, lnum = l, col = cur[2] })
end

-- Neovim never leaves the cursor outside the view, so when the cursor line is too
-- short to reach the new left column, the cursor moves to the nearest visible
-- line that is long enough.
local function line_reaching(col)
  local cur = api.nvim_win_get_cursor(0)[1]
  if fn.strdisplaywidth(fn.getline(cur)) > col then return cur end
  local best, dist
  for l = fn.line('w0'), fn.line('w$') do
    if fn.strdisplaywidth(fn.getline(l)) > col then
      local d = math.abs(l - cur)
      if not dist or d < dist then best, dist = l, d end
    end
  end
  return best or cur
end

function M.scroll_left(col)
  col = math.max(0, col)
  local info = fn.getwininfo(api.nvim_get_current_win())[1]
  local vw = math.max(1, info.width - info.textoff)
  local lnum = line_reaching(col)
  local cur = api.nvim_win_get_cursor(0)
  local vc = (lnum == cur[1]) and fn.virtcol('.') or (col + 1)
  local target = math.max(col + 1, math.min(vc, col + vw))
  local bytecol = fn.virtcol2col(0, lnum, target) - 1
  fn.winrestview({ leftcol = col, lnum = lnum, col = bytecol })
end

function M.set_numbers(on) vim.o.number = on and true or false end
function M.set_wrap(on) vim.o.wrap = on and true or false end

-- select the whole document without the easy mode jumping back to Insert
function M.select_all()
  M.feeding = vim.loop.now()
  local k = api.nvim_replace_termcodes('<C-\\><C-N>ggVG<C-G>', true, false, true)
  api.nvim_feedkeys(k, 'n', false)
end

M.state()
