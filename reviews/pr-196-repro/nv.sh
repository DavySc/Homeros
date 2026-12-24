#!/bin/bash
# nv.sh KEYS...: each KEYS (nvim notation) in a fresh nvim on ${T:-t.txt}, 'nomodifiable': cursor, mode seen, InsertEnter, v:errmsg
for k; do nvim --clean --headless -c 'set noswapfile' -c "edit ${T:-t.txt}" -c 'setlocal nomodifiable' -c 'let g:ins=0 | au InsertEnter * let g:ins=1' -c "call feedkeys(nvim_replace_termcodes('$k', v:true, v:true, v:true), 'xt')" -c "call writefile([printf('%-14s line=%d of %d col=%d InsertEnter=%d errmsg=[%s]', '$k', line('.')-1, line('\$'), col('.')-1, g:ins, v:errmsg)], '/dev/stdout', 'a')" -c 'qa!' 2>/dev/null; done
