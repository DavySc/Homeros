#!/bin/sh
exec emacs --batch -l /home/claude/rv/levels.el "$2" c-mode 2>/dev/null
