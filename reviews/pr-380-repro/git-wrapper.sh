#!/bin/sh
echo "$*" | sed 's/.*diff.ignoreSubmodules=dirty //' >> /tmp/gw/log
exec /usr/bin/git "$@"
