#!/bin/sh
# From the repository's root, after `make test` built the sanitizer objects:
#   sh reviews/pr-220-repro/mk.sh && build/p220 SCENARIO
# SCENARIO: spacedb fordb long twice mode644 empty crlf nofile outside leak keys second-keys,
# and wo as another user (setpriv --reuid 65534 --regid 65534 --clear-groups build/p220 wo).
# Windows: . tools/winpass.sh; winlink build/win/p220w.exe reviews/pr-220-repro/p220w.c; wine build/win/p220w.exe
make -s -f reviews/pr-220-repro/Makefile.rv rvprobe
