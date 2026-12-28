#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
command -v nvim >/dev/null 2>&1 || exit 77
root=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
LUVAREK_PRELUDE="$root/src/prelude.lua" LUVAREK_TEST_DIR="$tmp" LUVAREK_TEST_LUA="$root/tests/nvim-core.lua" \
  nvim --headless -u NONE -i NONE --noplugin -n \
    -c 'lua local ok,e=xpcall(function() dofile(vim.env.LUVAREK_TEST_LUA) end,debug.traceback); if not ok then io.stderr:write(e.."\n"); vim.cmd("cquit 1") else vim.cmd("qa!") end'
