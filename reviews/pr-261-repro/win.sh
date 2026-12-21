#!/usr/bin/env bash
# Builds test_review261_win.c for Windows as src/tools/check.sh builds
# test_tools_win.c, and runs it under Wine.
set -eu
cd "$(dirname "$0")/../.."
. tools/winpass.sh
mkdir -p build/win
[ -n "${XDG_RUNTIME_DIR:-}" ] || { export XDG_RUNTIME_DIR=$PWD/build/win/run; mkdir -p -m 700 "$XDG_RUNTIME_DIR"; }
export WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=" WINEPREFIX=$PWD/build/win/prefix-tools
winlink build/win/test_review261_win.exe reviews/pr-261-repro/test_review261_win.c
pass 600 build/win/test_review261_win.exe wine
