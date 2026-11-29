#!/bin/bash
# logs both directions of the server's pipes with wall-clock stamps: LSPLOG.in (editor to server), LSPLOG.out
python3 $S/wrap/stamp.py "$LSPLOG.in" | $S/cs-env/bin/csharp-ls "$@" | python3 $S/wrap/stamp.py "$LSPLOG.out"
