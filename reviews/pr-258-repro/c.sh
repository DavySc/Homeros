#!/bin/bash
# c.sh: p.sh with the results cut from the output unless RES=1
if [ -n "$RES" ]; then ./p.sh "$@"; else ./p.sh "$@" | awk '/^results:/{skip=1; next} skip&&/<<<$/{skip=0; next} !skip'; fi
