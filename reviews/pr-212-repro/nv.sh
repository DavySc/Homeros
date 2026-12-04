#!/bin/bash
export PATH=/home/claude/tools-env/bin:$PATH
cd /tmp/st && KEYS="$1" timeout 20 nvim --headless --clean --cmd "let g:loaded_matchit=1" -l state.lua ${NTEXT:-text} 2>&1
