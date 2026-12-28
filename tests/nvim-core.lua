-- SPDX-License-Identifier: GPL-3.0-or-later
local dir=vim.env.LUVAREK_TEST_DIR
local fn,api=vim.fn,vim.api
dofile(vim.env.LUVAREK_PRELUDE)
local M=luvarek
local a=dir..'/one.py'
local b=dir..'/two.py'
local c=dir..'/readonly.py'
fn.writefile({'def example():','    token = "tokenizer"','    return token'},a)
fn.writefile({'token tokenizer'},b)
fn.writefile({'token'},c)
M.edit(a)
assert(vim.bo.filetype=='python','native filetype detection')
M.set_theme(0x26292f,0xdbe0e7,0x7d9b37,0x101010,true)
M.set_syntax(true)
assert(vim.bo.syntax=='python','native syntax enabled')
vim.cmd('syntax sync fromstart')
assert(fn.synID(1,1,1)>0,'Python keyword receives native syntax ID')
local bufA=api.nvim_get_current_buf()
M.edit(b)
local bufB=api.nvim_get_current_buf()
M.edit(c)
vim.bo.readonly=true
local bufC=api.nvim_get_current_buf()
local count=M.replace_all('token','value',2,'session')
assert(count[1]==3 and count[2]==2 and count[3]==1,'whole word session replacement; skip readonly')
assert(api.nvim_buf_get_lines(bufA,1,2,false)[1]=='    value = "tokenizer"','whole word only')
assert(api.nvim_buf_get_lines(bufB,0,1,false)[1]=='value tokenizer','other tab changed')
assert(api.nvim_buf_get_lines(bufC,0,1,false)[1]=='token','readonly unchanged')
assert(#M.modified_buffers()==2,'fresh modified buffer list')
assert(M.save_buf(bufA)=='ok' and M.save_buf(bufB)=='ok','save tabs')
assert(fn.readfile(a)[2]=='    value = "tokenizer"','written by Neovim')
assert(M.save_as(bufA,dir..'/saved.py')=='ok','save as')
assert(fn.filereadable(dir..'/saved.py')==1 and fn.filereadable(a)==1,'save as preserves original')
M.set_filetype('lua')
assert(vim.bo.filetype=='lua','manual filetype')
M.set_syntax(false)
assert(not M.syntax_enabled,'syntax toggle')
print('Neovim core regression tests passed')
