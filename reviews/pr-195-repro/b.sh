#!/bin/bash
# b.sh <probe>: builds /home/claude/rv/<probe>.c against the checkout's ASan objects
cd ${ROOT:-/home/claude/Homeros} && eval "$(sed "s# -o build/san/test_tools_oilbuf tests/test_tools_oilbuf.c# -I/home/claude/rv -Itests -o /home/claude/rv/$1 /home/claude/rv/$1.c#" /home/claude/rv/cmd.txt)"
